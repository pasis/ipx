// SPDX-License-Identifier: GPL-2.0
/* -*- linux-c -*-
 * sysctl_net_ipx.c: sysctl interface to net IPX subsystem.
 *
 * Begun April 1, 1996, Mike Shaver.
 * Added /proc/sys/net/ipx directory entry (empty =) ). [MS]
 * Added /proc/sys/net/ipx/ipx_pprop_broadcasting - acme March 4, 2001
 */

#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/sysctl.h>
#include <linux/version.h>
#include <net/net_namespace.h>
#include "net/ipx.h"

#ifndef CONFIG_SYSCTL
#error This file should not be compiled without CONFIG_SYSCTL defined
#endif

/* the template; every namespace gets a copy pointing at its own value */
static struct ctl_table ipx_table[] = {
	{
		.procname	= "ipx_pprop_broadcasting",
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec,
	},
#if LINUX_VERSION_CODE < KERNEL_VERSION(6,11,0)
	{ },
#endif
};

int ipx_sysctl_init_net(struct net *net)
{
	struct ipx_net *in = ipx_pernet(net);
	struct ctl_table *t;

	t = kmemdup(ipx_table, sizeof(ipx_table), GFP_KERNEL);
	if (!t)
		return -ENOMEM;
	t[0].data = &in->pprop_broadcasting;
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6,5,0)
	in->sysctl_header = register_net_sysctl_sz(net, "net/ipx", t,
						   ARRAY_SIZE(ipx_table));
#else
	in->sysctl_header = register_net_sysctl(net, "net/ipx", t);
#endif
	if (!in->sysctl_header) {
		kfree(t);
		return -ENOMEM;
	}
	in->sysctl_table = t;
	return 0;
}

void ipx_sysctl_exit_net(struct net *net)
{
	struct ipx_net *in = ipx_pernet(net);

	unregister_net_sysctl_table(in->sysctl_header);
	kfree(in->sysctl_table);
	in->sysctl_header = NULL;
	in->sysctl_table = NULL;
}
