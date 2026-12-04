// SPDX-License-Identifier: GPL-2.0
/*
 *	IPX proc routines
 *
 *	Copyright(C) Arnaldo Carvalho de Melo <acme@conectiva.com.br>, 2002
 */

#include <linux/init.h>
#ifdef CONFIG_PROC_FS
#include <linux/proc_fs.h>
#include <linux/spinlock.h>
#include <linux/seq_file.h>
#include <linux/export.h>
#include <linux/version.h>
#include <net/net_namespace.h>
#include <net/tcp_states.h>
#include "net/ipx.h"

static kuid_t ipx_get_socket_uid(struct sock *sk)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 16, 1)
    return sk_uid(sk);
#else
    return sock_i_uid(sk);
#endif
}

/* the IPX state of the namespace the proc file was opened in */
static struct ipx_net *ipx_seq_net(struct seq_file *seq)
{
	return ipx_pernet(seq_file_net(seq));
}

static void *ipx_seq_interface_start(struct seq_file *seq, loff_t *pos)
{
	struct ipx_net *in = ipx_seq_net(seq);

	spin_lock_bh(&in->interfaces_lock);
	return seq_list_start_head(&in->interfaces, *pos);
}

static void *ipx_seq_interface_next(struct seq_file *seq, void *v, loff_t *pos)
{
	return seq_list_next(v, &ipx_seq_net(seq)->interfaces, pos);
}

static void ipx_seq_interface_stop(struct seq_file *seq, void *v)
{
	spin_unlock_bh(&ipx_seq_net(seq)->interfaces_lock);
}

static int ipx_seq_interface_show(struct seq_file *seq, void *v)
{
	struct ipx_net *in = ipx_seq_net(seq);
	struct ipx_interface *i;

	if (v == &in->interfaces) {
		seq_puts(seq, "Network    Node_Address   Primary  Device     "
			      "Frame_Type");
#ifdef IPX_REFCNT_DEBUG
		seq_puts(seq, "  refcnt");
#endif
		seq_puts(seq, "\n");
		goto out;
	}

	i = list_entry(v, struct ipx_interface, node);
	seq_printf(seq, "%08X   ", ntohl(i->if_netnum));
	seq_printf(seq, "%02X%02X%02X%02X%02X%02X   ",
			i->if_node[0], i->if_node[1], i->if_node[2],
			i->if_node[3], i->if_node[4], i->if_node[5]);
	seq_printf(seq, "%-9s", i == in->primary_net ? "Yes" : "No");
	seq_printf(seq, "%-10s ", ipx_device_name(i));
	seq_printf(seq, "%-9s", ipx_frame_name(i->if_dlink_type));
#ifdef IPX_REFCNT_DEBUG
	seq_printf(seq, "%6d", refcount_read(&i->refcnt));
#endif
	seq_puts(seq, "\n");
out:
	return 0;
}

static void *ipx_seq_route_start(struct seq_file *seq, loff_t *pos)
{
	struct ipx_net *in = ipx_seq_net(seq);

	read_lock_bh(&in->routes_lock);
	return seq_list_start_head(&in->routes, *pos);
}

static void *ipx_seq_route_next(struct seq_file *seq, void *v, loff_t *pos)
{
	return seq_list_next(v, &ipx_seq_net(seq)->routes, pos);
}

static void ipx_seq_route_stop(struct seq_file *seq, void *v)
{
	read_unlock_bh(&ipx_seq_net(seq)->routes_lock);
}

static int ipx_seq_route_show(struct seq_file *seq, void *v)
{
	struct ipx_route *rt;

	if (v == &ipx_seq_net(seq)->routes) {
		seq_puts(seq, "Network    Router_Net   Router_Node\n");
		goto out;
	}

	rt = list_entry(v, struct ipx_route, node);

	seq_printf(seq, "%08X   ", ntohl(rt->ir_net));
	if (rt->ir_routed)
		seq_printf(seq, "%08X     %02X%02X%02X%02X%02X%02X\n",
			   ntohl(rt->ir_intrfc->if_netnum),
			   rt->ir_router_node[0], rt->ir_router_node[1],
			   rt->ir_router_node[2], rt->ir_router_node[3],
			   rt->ir_router_node[4], rt->ir_router_node[5]);
	else
		seq_puts(seq, "Directly     Connected\n");
out:
	return 0;
}

/*
 * Socket iteration: whenever the iterator stands on a socket, the
 * if_sklist_lock of that socket's interface is held (inside the
 * interfaces_lock taken in start).  stop releases both, so a read()
 * that ends in the middle of the list leaves no lock behind.
 */
static struct sock *ipx_seq_socket_from(struct ipx_net *in,
					struct ipx_interface *i)
{
	list_for_each_entry_from(i, &in->interfaces, node) {
		spin_lock_bh(&i->if_sklist_lock);
		if (!hlist_empty(&i->if_sklist))
			return sk_head(&i->if_sklist);
		spin_unlock_bh(&i->if_sklist_lock);
	}
	return NULL;
}

static struct sock *ipx_get_socket_idx(struct ipx_net *in, loff_t pos)
{
	struct ipx_interface *i;
	struct sock *s;

	list_for_each_entry(i, &in->interfaces, node) {
		spin_lock_bh(&i->if_sklist_lock);
		sk_for_each(s, &i->if_sklist) {
			if (!pos)
				return s;
			--pos;
		}
		spin_unlock_bh(&i->if_sklist_lock);
	}
	return NULL;
}

static void *ipx_seq_socket_start(struct seq_file *seq, loff_t *pos)
{
	struct ipx_net *in = ipx_seq_net(seq);
	loff_t l = *pos;

	spin_lock_bh(&in->interfaces_lock);
	return l ? ipx_get_socket_idx(in, --l) : SEQ_START_TOKEN;
}

static void *ipx_seq_socket_next(struct seq_file *seq, void *v, loff_t *pos)
{
	struct ipx_net *in = ipx_seq_net(seq);
	struct ipx_interface *i;
	struct sock *next;

	++*pos;
	if (v == SEQ_START_TOKEN)
		return ipx_seq_socket_from(in, list_first_entry(&in->interfaces,
					struct ipx_interface, node));
	next = sk_next(v);
	if (next)
		return next;
	i = ipx_sk(v)->intrfc;
	spin_unlock_bh(&i->if_sklist_lock);
	return ipx_seq_socket_from(in, list_next_entry(i, node));
}

static void ipx_seq_socket_stop(struct seq_file *seq, void *v)
{
	if (v && v != SEQ_START_TOKEN)
		spin_unlock_bh(&ipx_sk(v)->intrfc->if_sklist_lock);
	spin_unlock_bh(&ipx_seq_net(seq)->interfaces_lock);
}

static int ipx_seq_socket_show(struct seq_file *seq, void *v)
{
	struct sock *s;
	struct ipx_sock *ipxs;

	if (v == SEQ_START_TOKEN) {
#ifdef CONFIG_IPX_INTERN
		seq_puts(seq, "Local_Address               "
			      "Remote_Address              Tx_Queue  "
			      "Rx_Queue  State  Uid\n");
#else
		seq_puts(seq, "Local_Address  Remote_Address              "
			      "Tx_Queue  Rx_Queue  State  Uid\n");
#endif
		goto out;
	}

	s = v;
	ipxs = ipx_sk(s);
#ifdef CONFIG_IPX_INTERN
	seq_printf(seq, "%08X:%02X%02X%02X%02X%02X%02X:%04X  ",
		   ntohl(ipxs->intrfc->if_netnum),
		   ipxs->node[0], ipxs->node[1], ipxs->node[2], ipxs->node[3],
		   ipxs->node[4], ipxs->node[5], ntohs(ipxs->port));
#else
	seq_printf(seq, "%08X:%04X  ", ntohl(ipxs->intrfc->if_netnum),
		   ntohs(ipxs->port));
#endif	/* CONFIG_IPX_INTERN */
	if (s->sk_state != TCP_ESTABLISHED)
		seq_printf(seq, "%-28s", "Not_Connected");
	else {
		seq_printf(seq, "%08X:%02X%02X%02X%02X%02X%02X:%04X  ",
			   ntohl(ipxs->dest_addr.net),
			   ipxs->dest_addr.node[0], ipxs->dest_addr.node[1],
			   ipxs->dest_addr.node[2], ipxs->dest_addr.node[3],
			   ipxs->dest_addr.node[4], ipxs->dest_addr.node[5],
			   ntohs(ipxs->dest_addr.sock));
	}

	seq_printf(seq, "%08X  %08X  %02X     %03u\n",
		   sk_wmem_alloc_get(s),
		   sk_rmem_alloc_get(s),
		   s->sk_state,
		   from_kuid_munged(seq_user_ns(seq), ipx_get_socket_uid(s)));
out:
	return 0;
}

static const struct seq_operations ipx_seq_interface_ops = {
	.start  = ipx_seq_interface_start,
	.next   = ipx_seq_interface_next,
	.stop   = ipx_seq_interface_stop,
	.show   = ipx_seq_interface_show,
};

static const struct seq_operations ipx_seq_route_ops = {
	.start  = ipx_seq_route_start,
	.next   = ipx_seq_route_next,
	.stop   = ipx_seq_route_stop,
	.show   = ipx_seq_route_show,
};

static const struct seq_operations ipx_seq_socket_ops = {
	.start  = ipx_seq_socket_start,
	.next   = ipx_seq_socket_next,
	.stop   = ipx_seq_socket_stop,
	.show   = ipx_seq_socket_show,
};

int ipx_proc_init_net(struct net *net)
{
	struct ipx_net *in = ipx_pernet(net);
	struct proc_dir_entry *d;

	d = proc_net_mkdir(net, "ipx", net->proc_net);
	if (!d)
		return -ENOMEM;
	if (!proc_create_net("interface", 0444, d, &ipx_seq_interface_ops,
			     sizeof(struct seq_net_private)) ||
	    !proc_create_net("route", 0444, d, &ipx_seq_route_ops,
			     sizeof(struct seq_net_private)) ||
	    !proc_create_net("socket", 0444, d, &ipx_seq_socket_ops,
			     sizeof(struct seq_net_private))) {
		remove_proc_subtree("ipx", net->proc_net);
		return -ENOMEM;
	}
	in->proc_dir = d;
	return 0;
}

void ipx_proc_exit_net(struct net *net)
{
	remove_proc_subtree("ipx", net->proc_net);
	ipx_pernet(net)->proc_dir = NULL;
}

#else /* CONFIG_PROC_FS */

int ipx_proc_init_net(struct net *net)
{
	return 0;
}

void ipx_proc_exit_net(struct net *net)
{
}

#endif /* CONFIG_PROC_FS */
