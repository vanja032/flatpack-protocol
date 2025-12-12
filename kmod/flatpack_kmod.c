/*
 * Copyright (C) 2025, Vanja Sretenovic <business@vanjasretenovic.com>
 * https://github.com/vanja032
 *
 * This software is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

// SPDX-License-Identifier: GPL-2.0-or-later
// Flatpack Protocol - kernel module (EtherType Handler)

#include <linux/debugfs.h>
#include <linux/etherdevice.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/percpu.h>
#include <linux/skbuff.h>
#include <linux/uaccess.h>
#include <string.h>

#define DRV_NAME "flatpack"
#define DRV_VERSION_MAJOR 1
#define DRV_VERSION_MINOR 0
#define DRV_VERSION_PATCH 0
#define FLATPACK_HDR_SIZE                                                      \
  10 // 10 bytes for the header (3 bytes version - major.minor.patch, 1 byte
     // type, 2 bytes reserved, 4 bytes payload length)

// -------------------Flatpack Types---------------------
#define FLATPACK_TYPE_DATA 0
#define FLATPACK_TYPE_ACK 1
#define FLATPACK_TYPE_NACK 2
#define FLATPACK_TYPE_ERROR 3
#define FLATPACK_TYPE_HEARTBEAT 4
#define FLATPACK_TYPE_RESET 5
#define FLATPACK_TYPE_CONFIG 6
#define FLATPACK_TYPE_LOG 7

// -------------------Module Parameters-------------------
static u16 eth_type = 0x88B5; // Default EtherType
module_param(eth_type, ushort, 0644);
MODULE_PARM_DESC(eth_type, "Flatpack EtherType to handle (u16)");

static char ifname[IFNAMSIZ] = "eth0"; // Default interface name
module_param_string(ifname, ifname, IFNAMSIZ, 0644);
MODULE_PARM_DESC(ifname, "Interface name to accept Flatpack packets from");

static u8 log_level = 1; // Default log level (0 = silent, 1 = info, 2 = debug)
module_param(log_level, byte, 0644);
MODULE_PARM_DESC(log_level, "Log level (0 = silent, 1 = info, 2 = debug)");

// -----------------Wire Header Structure-----------------
struct __packed flatpack_hdr {
  u8 version_major;   // 1 byte
  u8 version_minor;   // 1 byte
  u8 version_patch;   // 1 byte
  u8 type;            // 1 byte
  __be16 reserved;    // 2 bytes
  __be32 payload_len; // 4 bytes
};

// ---------------------Internal Stats---------------------
struct flatpack_stats {
  // RX Total Stats
  u64 rx_packets;
  u64 rx_bytes;
  // RX Type Stats
  u64 rx_data_packets;
  u64 rx_ack_packets;
  u64 rx_nack_packets;
  u64 rx_error_packets;
  u64 rx_heartbeat_packets;
  u64 rx_reset_packets;
  u64 rx_config_packets;
  u64 rx_log_packets;
  // RX Errors
  u64 rx_errors;
  u64 rx_if_rejected;
  u64 rx_version_rejected;
  u64 rx_type_rejected;
  u64 rx_hdr_rejected;
};

DEFINE_PER_CPU(struct flatpack_stats, fp_stats) = {0};

// ---------------------Module Debugfs---------------------
static struct dentry *debugfs_dir;

static int debugfs_stats_show(struct seq_file *m, void *v) {
  struct flatpack_stats sum = {0};
  int cpu;

  for_each_possible_cpu(cpu) {
    const struct flatpack_stats *stats = per_cpu_ptr(&fp_stats, cpu);
    // RX Total Stats
    sum.rx_packets += stats->rx_packets;
    sum.rx_bytes += stats->rx_bytes;
    // RX Errors
    sum.rx_errors += stats->rx_errors;
    sum.rx_if_rejected += stats->rx_if_rejected;
    sum.rx_version_rejected += stats->rx_version_rejected;
    sum.rx_type_rejected += stats->rx_type_rejected;
    sum.rx_hdr_rejected += stats->rx_hdr_rejected;

    // RX Type Stats
    sum.rx_data_packets += stats->rx_data_packets;
    sum.rx_ack_packets += stats->rx_ack_packets;
    sum.rx_nack_packets += stats->rx_nack_packets;
    sum.rx_error_packets += stats->rx_error_packets;
    sum.rx_heartbeat_packets += stats->rx_heartbeat_packets;
    sum.rx_reset_packets += stats->rx_reset_packets;
    sum.rx_config_packets += stats->rx_config_packets;
    sum.rx_log_packets += stats->rx_log_packets;
  };

  seq_printf(m, "---------Flatpack protocol stats----------\n");
  // RX Total Stats
  seq_printf(m, "--Total Stats-----------------------------\n");
  seq_printf(m, "Total RX Packets: %llu\n", sum.rx_packets);
  seq_printf(m, "Total RX Bytes: %llu\n", sum.rx_bytes);
  // RX Errors
  seq_printf(m, "--RX Errors-------------------------------\n");
  seq_printf(m, "Total RX Errors: %llu\n", sum.rx_errors);
  seq_printf(m, "Total RX IF Rejected: %llu\n", sum.rx_if_rejected);
  seq_printf(m, "Total RX Version Rejected: %llu\n", sum.rx_version_rejected);
  seq_printf(m, "Total RX Type Rejected: %llu\n", sum.rx_type_rejected);
  seq_printf(m, "Total RX HDR Rejected: %llu\n", sum.rx_hdr_rejected);
  // RX Type Stats
  seq_printf(m, "--RX Type Stats---------------------------\n");
  seq_printf(m, "Total RX Data Packets: %llu\n", sum.rx_data_packets);
  seq_printf(m, "Total RX ACK Packets: %llu\n", sum.rx_ack_packets);
  seq_printf(m, "Total RX NACK Packets: %llu\n", sum.rx_nack_packets);
  seq_printf(m, "Total RX Error Packets: %llu\n", sum.rx_error_packets);
  seq_printf(m, "Total RX Heartbeat Packets: %llu\n", sum.rx_heartbeat_packets);
  seq_printf(m, "Total RX Reset Packets: %llu\n", sum.rx_reset_packets);
  seq_printf(m, "Total RX Config Packets: %llu\n", sum.rx_config_packets);
  seq_printf(m, "Total RX Log Packets: %llu\n", sum.rx_log_packets);
  return 0;
}

static int debugfs_stats_open(struct inode *inode, struct file *file) {
  return single_open(file, debugfs_stats_show, inode->i_private);
}

static const struct file_operations debugfs_stats_fops = {
    .owner = THIS_MODULE,
    .open = debugfs_stats_open,
    .read = seq_read,
    .llseek = seq_lseek,
    .release = single_release,
};

// -------------------Module Functions---------------------
static int flatpack_rx(struct sk_buff *skb, struct net_device *dev,
                       struct packet_type *pt, struct net_device *orig_dev) {
  struct flatpack_stats *stats = this_cpu_ptr(&fp_stats);
  struct flatpack_hdr *hdr;
  unsigned int hdr_len = sizeof(*hdr);

  if (ifname[0] && strcmp(dev->name, ifname[0]) != 0) {
    stats->rx_if_rejected++;
    kfree_skb(skb);
    return NET_RX_DROP;
  }

  if (skb->len < hdr_len || !pskb_may_pull(skb, hdr_len)) {
    stats->rx_hdr_rejected++;
    kfree_skb(skb);
    return NET_RX_DROP;
  }

  hdr = (struct flatpack_hdr *)skb->data;

  if (hdr->version_major != DRV_VERSION_MAJOR ||
      hdr->version_minor != DRV_VERSION_MINOR ||
      hdr->version_patch != DRV_VERSION_PATCH) {
    stats->rx_version_rejected++;
    kfree_skb(skb);
    return NET_RX_DROP;
  }

  if (hdr->type != FLATPACK_TYPE_DATA && hdr->type != FLATPACK_TYPE_ACK &&
      hdr->type != FLATPACK_TYPE_NACK && hdr->type != FLATPACK_TYPE_ERROR &&
      hdr->type != FLATPACK_TYPE_HEARTBEAT &&
      hdr->type != FLATPACK_TYPE_RESET && hdr->type != FLATPACK_TYPE_CONFIG &&
      hdr->type != FLATPACK_TYPE_LOG) {
    stats->rx_type_rejected++;
    kfree_skb(skb);
    return NET_RX_DROP;
  }

  stats->rx_packets++;
  stats->rx_bytes += skb->len;

  // Pull the header from the skb
  skb_pull(skb, hdr_len);

  switch (hdr->type) {
  case FLATPACK_TYPE_DATA:
    stats->rx_data_packets++;
    break;
  case FLATPACK_TYPE_ACK:
    stats->rx_ack_packets++;
    break;
  case FLATPACK_TYPE_NACK:
    stats->rx_nack_packets++;
    break;
  case FLATPACK_TYPE_ERROR:
    stats->rx_error_packets++;
    break;
  case FLATPACK_TYPE_HEARTBEAT:
    stats->rx_heartbeat_packets++;
    break;
  case FLATPACK_TYPE_RESET:
    stats->rx_reset_packets++;
    break;
  case FLATPACK_TYPE_CONFIG:
    stats->rx_config_packets++;
    break;
  case FLATPACK_TYPE_LOG:
    stats->rx_log_packets++;
    break;
  default:
    stats->rx_type_rejected++;
    kfree_skb(skb);
    return NET_RX_DROP;
  }

  if (log_level >= 2) {
    pr_info("Flatpack protocol module received packet: %d {%d bytes}\n",
            hdr->type, skb->len);
  }

  kfree_skb(skb);
  return NET_RX_SUCCESS;
}

static struct packet_type flatpack_pt = {
    .type = cpu_to_be16(0),
    .func = flatpack_rx,
};

// -----------------Module Init and Exit-------------------

static int __init flatpack_init(void) {
  // Register the Flatpack EtherType
  flatpack_pt.type = cpu_to_be16(eth_type);
  dev_add_pack(&flatpack_pt);

  // Create the debugfs
  debugfs_dir = debugfs_create_dir(DRV_NAME, NULL);
  if (debugfs_dir) {
    debugfs_create_file("stats", 0444, debugfs_dir, NULL, &debugfs_stats_fops);
    debugfs_create_u16("ethertype", 0444, debugfs_dir, &eth_type);
    debugfs_create_str("interface", 0444, debugfs_dir, (char **)ifname);
    debugfs_create_u8("log_level", 0444, debugfs_dir, &log_level);
  }

  if (log_level >= 1) {
    pr_info("Flatpack protocol module loaded\n");
    pr_info("EtherType: %#x\n", eth_type);
    pr_info("Interface: %s\n", ifname);
    pr_info("Log level: %d\n", log_level);
  }
  return 0;
}

static void __exit flatpack_exit(void) {
  dev_remove_pack(&flatpack_pt);
  debugfs_remove_recursive(debugfs_dir);
  if (log_level >= 1) {
    pr_info("Flatpack protocol module unloaded\n");
  }
}

module_init(flatpack_init);
module_exit(flatpack_exit);

// ---------------------Module License---------------------
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Vanja Sretenovic");
MODULE_DESCRIPTION("Flatpack Protocol - kernel module (EtherType Handler)");
MODULE_VERSION(DRV_VERSION_MAJOR "." DRV_VERSION_MINOR "." DRV_VERSION_PATCH);