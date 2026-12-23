# Inbound links on AREDN mesh: test plan

Other nodes on the AREDN mesh dial this node (in AREDN mesh mode) to prove
that real inbound links work. The script
[`tools/aredninbound.py`](../../tools/aredninbound.py) watches the node and
checks each call, the hangup, and the node health. `inboundtest.py` uses
bogus IAX2 packets from this computer; this plan uses real nodes on the mesh.

## What to set up first

1. Run the health gate in [`PLAN.md`](PLAN.md): no links up, three status
   reads, uptime up, reset reason same, internal RAM above 20 KB.
2. Settings > Network: *Network mode* is **AREDN mesh**, and this node has a
   mesh address the other nodes can reach (Ethernet module or WiFi). If this
   node has an Ethernet add-on on a home LAN and WiFi on the mesh at the same
   time, unplug Ethernet or set *Connection* to **WiFi** only. With both up,
   the node sends traffic to every mesh subnet except WiFi's own out the
   Ethernet gateway, so remote nodes on other subnets cannot connect. The
   script gives a WARN for this.
3. Settings > Peers and access > *Static peers*: one row for each node that
   will dial in, with its node number and its mesh host name or IP, port 4569.
   In AREDN mode the node checks an incoming caller only against this table:
   it looks up the calling node number and compares that address with the
   address the call came from. A node that is not in the table is refused
   ("Address does not match node registration"). Use the mesh IP as the host
   if a `.local.mesh` name does not resolve.
4. *Maximum links* at least the number of dialing nodes. *Require IAX2 call
   tokens on inbound calls* on. *Allow only these nodes* empty or includes
   every dialing node; *Deny these nodes* does not.
5. This node is accepting inbound links: no `*949` (refuse) and no `*903`
   (transmitter off) since the last restart. The script checks both.
6. On each remote node, check its own address for this node. A stock AllStar
   node needs a line in `rpt.conf` under `[nodes]` in the form
   `NODE = radio@HOST/NODE,NONE`: for example
   `634936 = radio@10.80.211.251/634936,NONE`. The number after the slash is
   the called node number, and it must equal this node's number. This node
   rejects a call with a different called number ("No such node"). The remote
   node must also be able to reach this node's mesh IP (try `ping` first).
7. Tell the operator at each remote node to dial this node with `*3 <this node
   number>` (or from its web page), and to hang up with `*1 <this node number>`
   or `*806`.
8. Put this node's radio on a dummy load or a quiet frequency: the links
   announce themselves and key the transmitter.

## Run the script

    NODE_PW=… python tools/aredninbound.py --host <this node's mesh IP> \
        --expect <node1>:<mesh IP> --expect <node2>:<mesh IP> --timeout 180

1. The preflight prints PASS or FAIL for network mode, incoming enabled,
   link slots, call tokens, and the static peer and allow/deny entry of each
   expected node. Fix a FAIL before the calls.
2. Tell each remote node operator to dial in, one at a time or together. The
   script prints each link when it comes up, with its source address.
3. When all links are up, tell them to hang up. The script prints each link
   going down and ends 15 s after the last one, or at `--timeout`.
4. By hand while the links are up: key each remote node and check the audio
   comes through on this node, and check the *Connected nodes* tile shows each
   link in transceive mode; check the link drops on `*1`.

## What it checks

- Network mode is AREDN, node accepts inbound links, link slots fit the test,
  call tokens are on.
- Each expected node is in Static peers, its host resolves, and the allow and
  deny lists permit it.
- Each expected node dials in and appears as an inbound up link. If `:IP` was
  given, the source address matches it.
- Each expected link goes away again after the remote hangs up.
- No other node dials in (WARN if one does), the node does not reset, uptime
  only goes up, every status poll answers, no audio overrun, internal RAM
  stays above 20 KB (WARN below).
- The node log is searched for inbound and rejection lines.

## Refusals and limits: by hand

Use the log with `--expect-reject NODE[:IP]` to check a refusal:

    --expect-reject 999999:10.51.0.99

- **Node not in Static peers.** Have that mesh node dial this node. It must be
  refused; the log shows `inbound <node> from <ip> rejected (address check)`.
- **Refuse incoming on this node.** Key `*949`, have a known node dial in:
  the log shows `rejected call from <ip>: Node is not accepting connections`.
  Key `*950` to accept again.
- **Link limit.** Set *Maximum links* to 1, link one node, then have a second
  one dial. The second gets `Too many links`; the first stays up. Put the
  setting back.
- **Calls from the wrong address.** Change one static peer's host to another
  IP, have that node dial: refused by the address check. Put the host back.

## Record the result

Copy the script output into `docs/testruns/<date>-aredn-inbound.log` and add a
row to [`README.md`](README.md): date, nodes that dialed, checks, result, log
name. A reboot is a FAIL: copy the console capture and note it in Defects.
