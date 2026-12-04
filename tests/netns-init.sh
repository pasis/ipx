#!/bin/bash
# /init of a test initramfs: bash, ip, insmod, rmmod, cat, sleep, grep, head,
# dmesg, mount, ipx_interface, ipx_internal_net (ipx-utils), ipxtest
# (tests/ipxtest.c, static) in /bin; llc, psnap, veth and ipx.ko in /mod.
export PATH=/bin
mount -t proc proc /proc; mount -t sysfs sys /sys; mount -t tmpfs run /run; mount -t devtmpfs dev /dev
for m in llc psnap veth ipx; do insmod /mod/$m.ko || echo "INSMOD FAIL $m"; done
echo "== init ns socket"; ipxtest probe
ip netns add a; ip netns add b
ip link add va type veth peer name vb
ip link set va netns a; ip link set vb netns b
ip -n a link set va address 02:00:00:00:00:0a up; ip -n b link set vb address 02:00:00:00:00:0b up
ip -n a link set lo up; ip -n b link set lo up
echo "== ns a socket"; ip netns exec a ipxtest probe
ip netns exec a ipx_interface add -p va EtherII 0x100 && echo "itf a ok"
ip netns exec b ipx_interface add -p vb EtherII 0x100 && echo "itf b ok"
echo "== internal nets with the same number in both (was global before)"
ip netns exec a ipx_internal_net add 0x77 1 2>&1
ip netns exec b ipx_internal_net add 0x77 1 2>&1
for n in a b; do echo "-- /proc/net/ipx/interface in $n"; ip netns exec $n cat /proc/net/ipx/interface; done
echo "-- /proc/net/ipx/interface in init ns"; cat /proc/net/ipx/interface
echo "-- sysctl in a"; ip netns exec a cat /proc/sys/net/ipx/ipx_pprop_broadcasting
echo "== a -> b over veth"
ip netns exec b ipxtest recv 100 5000 &
sleep 1
ip netns exec a ipxtest send 100 02000000000b 5000 hello-from-a
wait
echo "-- routes in b"; ip netns exec b cat /proc/net/ipx/route
echo "-- sockets in b while bound"; ip netns exec b bash -c 'ipxtest recv 100 5001 & sleep 0.5; cat /proc/net/ipx/socket; kill %1'
echo "== init ns cannot see ns b net"; ipxtest send 100 02000000000b 5000 x 2>&1
echo "== internal net 0x77 in two fresh namespaces"
ip netns add c; ip netns add d
ip netns exec c ipx_internal_net add 0x77 1 && echo "internal c ok"
ip netns exec d ipx_internal_net add 0x77 1 && echo "internal d ok"
ip netns exec c bash -c 'ipxtest recv 77 5002 & sleep 0.5; ipxtest send 77 000000000001 5002 loop-in-c; wait'
ip netns exec d cat /proc/net/ipx/interface
ip netns del c; ip netns del d
for fr in 802.2 SNAP 802.3; do
echo "== $fr between namespaces e and f"
ip netns add e; ip netns add f
ip link add xe type veth peer name xf
ip link set xe netns e; ip link set xf netns f
ip -n e link set xe address 02:00:00:00:00:0e up; ip -n f link set xf address 02:00:00:00:00:0f up
ip netns exec e ipx_interface add -p xe $fr 0x200; ip netns exec f ipx_interface add -p xf $fr 0x200
ip netns exec f ipxtest recv 200 5003 &
sleep 0.5
ip netns exec e ipxtest send 200 02000000000f 5003 $fr-e-to-f
wait
ip netns del e; ip netns del f
done
echo "== /proc/net/ipx/socket read in small chunks (lock leak regression)"
ip netns add g
ip link add xg type veth peer name xh
ip link set xg netns g
ip -n g link set xg address 02:00:00:00:00:1a up; ip -n g link set lo up
ip link set xh netns g; ip -n g link set xh address 02:00:00:00:00:1b up
ip netns exec g ipx_interface add -p xg EtherII 0x300
ip netns exec g ipx_interface add xh EtherII 0x301
ip netns exec g ipxtest hold 300 40 20 &
ip netns exec g ipxtest hold 301 40 20 &
sleep 2
for i in 1 2 3; do for bs in 1 7 100 1024 4096; do ip netns exec g ipxtest chunk /proc/net/ipx/socket $bs; done; done
ip netns exec g ipxtest chunk /proc/net/ipx/interface 10
ip netns exec g ipxtest chunk /proc/net/ipx/route 10
kill %1 %2 2>/dev/null; wait
ip netns exec g ipxtest chunk /proc/net/ipx/socket 1
ip netns del g
echo "== delete ns a, then b (a still has a bound-and-closed history)"
ip netns del a; ip netns del b; sleep 2
echo "== rmmod"; rmmod ipx && echo "RMMOD OK"
dmesg | grep -v "ipx: loading out-of-tree" | grep -iE "ipx|bug|warn|oops|leak|refcount|unregister_netdevice" | head -20
echo "== DONE"
echo o > /proc/sysrq-trigger
