#include "net.h"
#include "nic.h"
#include "e1000.h"
#include "rtl8139.h"
#include "rtl8169.h"
#include "ne2k.h"
#include "pcnet.h"
#include "rtl8822.h"
#include "rtl8125.h"
#include "timer.h"
#include "pci.h"

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;

void print(const char* text);
void putchar_os(uint32_t c);
void print_int(int number);
void print_error(const char* text);
void print_success(const char* text);
int strncmp(const char* a, const char* b, int n);

static const nic_driver_t *nic = 0;
static char net_detected_name[96] = "none";
static int net_detected = 0;

static u8  my_mac[6];
static u32 my_ip   = 0x0A00020FU;      /* 10.0.2.15  (QEMU usernet default) */
static u32 my_mask = 0xFFFFFF00U;      /* 255.255.255.0 */
static u32 my_gw   = 0x0A000202U;      /* 10.0.2.2   */
static u32 my_dns  = 0x0A000203U;      /* 10.0.2.3   */

static int net_state = 0;              /* 0 = not initialised, 1 = ready */

static u8  rxf[2048];                  /* incoming frame            */
static u8  txf[1536];                  /* outgoing Ethernet frame   */
static u8  ipb[1500];                  /* outgoing IP packet        */
static u8  udpb[600];                  /* outgoing UDP datagram     */
static u8  icmpb[128];                 /* outgoing ping (ours)      */
static u8  rplb[128];                  /* outgoing echo reply (peer's ping) */

static u16 ip_id = 1;
static int in_poll = 0;

static const u8 bcast_mac[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

static u16 rd16(const u8* p) { return (u16)(((u16)p[0] << 8) | p[1]); }

static u32 rd32(const u8* p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

static void wr16(u8* p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }

static void wr32(u8* p, u32 v)
{
    p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}

static void n_copy(u8* d, const u8* s, u32 n)
{
    for (u32 i = 0; i < n; i++)
        d[i] = s[i];
}

static void n_zero(u8* d, u32 n)
{
    for (u32 i = 0; i < n; i++)
        d[i] = 0;
}

static u16 cksum(const u8* d, u32 n)
{
    u32 s = 0;

    while (n > 1)
    {
        s += (u32)(((u32)d[0] << 8) | d[1]);
        d += 2;
        n -= 2;
    }

    if (n)
        s += (u32)d[0] << 8;

    while (s >> 16)
        s = (s & 0xFFFF) + (s >> 16);

    return (u16)(~s & 0xFFFF);
}

static void print_hex(u32 v, int digits)
{
    const char hex[] = "0123456789ABCDEF";

    for (int i = digits - 1; i >= 0; i--)
        putchar_os(hex[(v >> (i * 4)) & 0xF]);
}

static void print_ip(u32 ip)
{
    print_int((int)((ip >> 24) & 255)); putchar_os('.');
    print_int((int)((ip >> 16) & 255)); putchar_os('.');
    print_int((int)((ip >> 8) & 255));  putchar_os('.');
    print_int((int)(ip & 255));
}

static void print_mac(const u8* m)
{
    for (int i = 0; i < 6; i++)
    {
        print_hex(m[i], 2);
        if (i < 5)
            putchar_os(':');
    }
}

static void n_strcpy(char *dst, const char *src, unsigned int max)
{
    unsigned int i = 0;
    if (!dst || max == 0) return;
    if (!src) { dst[0] = 0; return; }
    while (src[i] && i + 1 < max) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void n_strcat(char *dst, const char *src, unsigned int max)
{
    unsigned int i = 0, j = 0;
    if (!dst || max == 0) return;
    while (dst[i] && i + 1 < max) i++;
    if (!src) return;
    while (src[j] && i + 1 < max) { dst[i++] = src[j++]; }
    dst[i] = 0;
}

static void append_hex16(char *dst, unsigned int max, unsigned int v)
{
    char tmp[5];
    const char hex[] = "0123456789ABCDEF";
    tmp[0] = hex[(v >> 12) & 0xF];
    tmp[1] = hex[(v >> 8) & 0xF];
    tmp[2] = hex[(v >> 4) & 0xF];
    tmp[3] = hex[v & 0xF];
    tmp[4] = 0;
    n_strcat(dst, tmp, max);
}

static void print_ms(u64 us)
{
    print_int((int)(us / 1000));
    putchar_os('.');
    print_int((int)((us % 1000) / 100));
}


static void net_poll(void);
static void handle_tcp(const u8* ip, const u8* pl, u32 pn, u32 src);

static int eth_send(const u8* dmac, u16 type, const u8* payload, u32 len)
{
    if (!nic || len > 1500)
        return -1;

    n_copy(txf, dmac, 6);
    n_copy(txf + 6, my_mac, 6);
    wr16(txf + 12, type);
    n_copy(txf + 14, payload, len);

    u32 total = 14 + len;

    if (total < 60)
    {
        n_zero(txf + total, 60 - total);
        total = 60;
    }

    return nic->send(txf, total);
}

#define ARP_N 4

static u32 arp_ip[ARP_N];
static u8  arp_mac[ARP_N][6];
static u8  arp_ok[ARP_N];
static int arp_next = 0;

static void arp_learn(u32 ip, const u8* mac)
{
    for (int i = 0; i < ARP_N; i++)
    {
        if (arp_ok[i] && arp_ip[i] == ip)
        {
            n_copy(arp_mac[i], mac, 6);
            return;
        }
    }

    int slot = arp_next;
    arp_next = (arp_next + 1) % ARP_N;

    arp_ip[slot] = ip;
    arp_ok[slot] = 1;
    n_copy(arp_mac[slot], mac, 6);
}

static int arp_find(u32 ip, u8* mac)
{
    for (int i = 0; i < ARP_N; i++)
    {
        if (arp_ok[i] && arp_ip[i] == ip)
        {
            n_copy(mac, arp_mac[i], 6);
            return 1;
        }
    }

    return 0;
}

static void arp_send(u16 op, const u8* tha, u32 tpa, const u8* eth_dst)
{
    u8 p[28];

    wr16(p, 1);                 /* Ethernet */
    wr16(p + 2, 0x0800);        /* IPv4     */
    p[4] = 6;
    p[5] = 4;
    wr16(p + 6, op);
    n_copy(p + 8, my_mac, 6);
    wr32(p + 14, my_ip);
    n_copy(p + 18, tha, 6);
    wr32(p + 24, tpa);

    eth_send(eth_dst, 0x0806, p, 28);
}

static int arp_resolve(u32 ip, u8* mac)
{
    static const u8 zero_mac[6] = { 0, 0, 0, 0, 0, 0 };

    if (arp_find(ip, mac))
        return 1;

    for (int attempt = 0; attempt < 3; attempt++)
    {
        arp_send(1, zero_mac, ip, bcast_mac);

        u64 t = timer_ms();

        while (timer_ms() - t < 1000)
        {
            net_poll();

            if (arp_find(ip, mac))
                return 1;

            __asm__ volatile ("pause");
        }
    }

    return 0;
}

static void handle_arp(const u8* a, u32 len)
{
    if (len < 28)
        return;

    if (rd16(a) != 1 || rd16(a + 2) != 0x0800 || a[4] != 6 || a[5] != 4)
        return;

    u16 op = rd16(a + 6);
    u8  sha[6];
    n_copy(sha, a + 8, 6);
    u32 spa = rd32(a + 14);
    u32 tpa = rd32(a + 24);

    if (spa != 0)
        arp_learn(spa, sha);

    if (op == 1 && tpa == my_ip)
        arp_send(2, sha, spa, sha);
}


static int ip_send_mac(const u8* dmac, u32 dst, u8 proto, const u8* pl, u32 len)
{
    if (len > sizeof(ipb) - 20)
        return -1;

    ipb[0] = 0x45;
    ipb[1] = 0;
    wr16(ipb + 2, (u16)(20 + len));
    wr16(ipb + 4, ip_id++);
    wr16(ipb + 6, 0x4000);              /* don't fragment */
    ipb[8] = 64;                        /* TTL            */
    ipb[9] = proto;
    wr16(ipb + 10, 0);
    wr32(ipb + 12, my_ip);
    wr32(ipb + 16, dst);
    wr16(ipb + 10, cksum(ipb, 20));
    n_copy(ipb + 20, pl, len);

    return eth_send(dmac, 0x0800, ipb, 20 + len);
}

static int ip_send(u32 dst, u8 proto, const u8* pl, u32 len)
{
    u8 mac[6];

    if (dst == 0xFFFFFFFFU)
    {
        n_copy(mac, bcast_mac, 6);
    }
    else
    {
        u32 next = ((dst & my_mask) == (my_ip & my_mask)) ? dst : my_gw;

        if (!arp_resolve(next, mac))
            return -1;
    }

    return ip_send_mac(mac, dst, proto, pl, len);
}

#define PING_ID 0x4E57                  /* "NW" */

static int ping_waiting = 0;
static u16 ping_seq = 0;
static int ping_got = 0;
static u32 ping_from = 0;
static u8  ping_ttl = 0;
static u64 ping_rx_us = 0;
static int ping_err = 0;                /* (type << 8) | code of an ICMP error */

static void handle_icmp(const u8* ip, const u8* pl, u32 pn, u32 src, const u8* smac)
{
    if (pn < 8)
        return;

    u8 type = pl[0];

    if (type == 8)                      /* somebody pings us */
    {
        if (pn > sizeof(rplb) || cksum(pl, pn) != 0)
            return;

        n_copy(rplb, pl, pn);
        rplb[0] = 0;
        wr16(rplb + 2, 0);
        wr16(rplb + 2, cksum(rplb, pn));
        ip_send_mac(smac, src, 1, rplb, pn);
    }
    else if (type == 0)                 /* echo reply */
    {
        if (ping_waiting && rd16(pl + 4) == PING_ID && rd16(pl + 6) == ping_seq)
        {
            ping_got = 1;
            ping_from = src;
            ping_ttl = ip[8];
            ping_rx_us = timer_us();
        }
    }
    else if (type == 3 || type == 11 || type == 12)   /* error about our packet */
    {
        const u8* orig = pl + 8;
        u32 left = pn - 8;

        if (left >= 28 && (orig[0] >> 4) == 4 && orig[9] == 1)
        {
            u32 ihl2 = (u32)(orig[0] & 15) * 4;

            if (ihl2 >= 20 && left >= ihl2 + 8 &&
                rd16(orig + ihl2 + 4) == PING_ID &&
                rd16(orig + ihl2 + 6) == ping_seq && ping_waiting)
            {
                ping_err = (type << 8) | pl[1];
            }
        }
    }
}

/* ---- UDP / DNS ---- */

static u8  dns_buf[512];
static u32 dns_len = 0;
static int dns_got = 0;
static int dns_wait = 0;
static u16 dns_sport = 0;

static int udp_send(u32 dst, u16 sport, u16 dport, const u8* data, u32 len)
{
    if (len > sizeof(udpb) - 8)
        return -1;

    wr16(udpb, sport);
    wr16(udpb + 2, dport);
    wr16(udpb + 4, (u16)(8 + len));
    wr16(udpb + 6, 0);                  /* checksum optional over IPv4 */
    n_copy(udpb + 8, data, len);

    return ip_send(dst, 17, udpb, 8 + len);
}

static void handle_udp(const u8* pl, u32 pn)
{
    if (pn < 8)
        return;

    u16 sport = rd16(pl);
    u16 dport = rd16(pl + 2);
    u32 ulen  = rd16(pl + 4);

    if (ulen < 8 || ulen > pn)
        return;

    if (dns_wait && !dns_got && sport == 53 && dport == dns_sport)
    {
        u32 n = ulen - 8;

        if (n > sizeof(dns_buf))
            n = sizeof(dns_buf);

        n_copy(dns_buf, pl + 8, n);
        dns_len = n;
        dns_got = 1;
    }
}

static void handle_ip(const u8* p, u32 len, const u8* smac)
{
    if (len < 20 || (p[0] >> 4) != 4)
        return;

    u32 ihl = (u32)(p[0] & 15) * 4;

    if (ihl < 20 || ihl > len)
        return;

    u32 tot = rd16(p + 2);

    if (tot < ihl || tot > len)
        return;

    if (cksum(p, ihl) != 0)
        return;

    if (rd16(p + 6) & 0x3FFF)
        return;

    u32 src = rd32(p + 12);
    u32 dst = rd32(p + 16);

    if (dst != my_ip && dst != 0xFFFFFFFFU)
        return;

    if (p[9] == 1)
        handle_icmp(p, p + ihl, tot - ihl, src, smac);
    else if (p[9] == 17)
        handle_udp(p + ihl, tot - ihl);
    else if (p[9] == 6)
        handle_tcp(p, p + ihl, tot - ihl, src);
}

static void handle_frame(const u8* f, u32 len)
{
    if (len < 14)
        return;

    u16 type = rd16(f + 12);

    if (type == 0x0806)
        handle_arp(f + 14, len - 14);
    else if (type == 0x0800)
        handle_ip(f + 14, len - 14, f + 6);
}

static void net_poll(void)
{
    if (in_poll || !nic)
        return;

    in_poll = 1;

    for (int i = 0; i < 16; i++)
    {
        int n = nic->recv(rxf, sizeof(rxf));

        if (n <= 0)
            break;

        handle_frame(rxf, (u32)n);
    }

    in_poll = 0;
}

static u32 n_len(const char* s)
{
    u32 n = 0;
    while (s[n])
        n++;
    return n;
}

/* Builds an A/IN query for `name`. Returns its length, or -1 if the name is bad. */
static int dns_build(const char* name, u16 id, u8* q)
{
    u32 nlen = n_len(name);

    if (nlen == 0 || nlen > 253)
        return -1;

    wr16(q, id);
    wr16(q + 2, 0x0100);                /* recursion desired */
    wr16(q + 4, 1);                     /* one question      */
    wr16(q + 6, 0);
    wr16(q + 8, 0);
    wr16(q + 10, 0);

    u32 pos = 12;
    u32 i = 0;

    while (i < nlen)
    {
        u32 label_at = pos++;
        u32 label_len = 0;

        while (i < nlen && name[i] != '.')
        {
            if (label_len >= 63)
                return -1;

            q[pos++] = (u8)name[i++];
            label_len++;
        }

        if (label_len == 0)
            return -1;                  /* "..", leading dot */

        q[label_at] = (u8)label_len;

        if (i < nlen)
            i++;                        /* skip the dot */
    }

    q[pos++] = 0;
    wr16(q + pos, 1);                   /* type A     */
    wr16(q + pos + 2, 1);               /* class IN   */

    return (int)(pos + 4);
}

/* Returns the offset just past the (possibly compressed) name at `pos`, or -1. */
static int dns_skip_name(const u8* b, u32 len, u32 pos)
{
    while (pos < len)
    {
        u8 c = b[pos];

        if (c == 0)
            return (int)(pos + 1);

        if ((c & 0xC0) == 0xC0)
            return (pos + 2 <= len) ? (int)(pos + 2) : -1;

        pos += 1u + c;
    }

    return -1;
}

/* Result: 1 = got an address, 0 = no such name / no A record, -1 = malformed. */
static int dns_parse(const u8* b, u32 len, u16 id, u32* ip_out)
{
    if (len < 12 || rd16(b) != id)
        return -1;

    u16 flags = rd16(b + 2);

    if (!(flags & 0x8000))
        return -1;

    if ((flags & 0x000F) != 0)
        return 0;                       /* NXDOMAIN, SERVFAIL, ... */

    u32 qd = rd16(b + 4);
    u32 an = rd16(b + 6);
    u32 pos = 12;

    for (u32 i = 0; i < qd; i++)
    {
        int p = dns_skip_name(b, len, pos);

        if (p < 0 || (u32)p + 4 > len)
            return -1;

        pos = (u32)p + 4;
    }

    for (u32 i = 0; i < an; i++)
    {
        int p = dns_skip_name(b, len, pos);

        if (p < 0 || (u32)p + 10 > len)
            return -1;

        u32 at = (u32)p;
        u16 type = rd16(b + at);
        u16 cls  = rd16(b + at + 2);
        u32 rdl  = rd16(b + at + 8);

        at += 10;

        if (at + rdl > len)
            return -1;

        if (type == 1 && cls == 1 && rdl == 4)
        {
            *ip_out = rd32(b + at);
            return 1;
        }

        pos = at + rdl;                 /* CNAME and friends: keep looking */
    }

    return 0;
}

static int dns_resolve(const char* name, u32* ip_out)
{
    u8 q[300];

    for (int attempt = 0; attempt < 3; attempt++)
    {
        u16 id = (u16)(timer_us() & 0xFFFF) ^ (u16)(attempt * 0x1111);
        int qlen = dns_build(name, id, q);

        if (qlen < 0)
            return -1;

        dns_sport = (u16)(49152 + (id & 0x3FF));
        dns_got = 0;
        dns_wait = 1;

        if (udp_send(my_dns, dns_sport, 53, q, (u32)qlen) < 0)
        {
            dns_wait = 0;
            continue;
        }

        u64 t = timer_ms();

        while (!dns_got && timer_ms() - t < 3000)
        {
            net_poll();
            __asm__ volatile ("pause");
        }

        dns_wait = 0;

        if (!dns_got)
            continue;

        int r = dns_parse(dns_buf, dns_len, id, ip_out);

        if (r >= 0)
            return r;
    }

    return -2;
}

/* ---- Minimal TCP (one active outgoing connection) ----
 * Enough for HTTP/1.0 GET. No sockets, retransmit queue or window
 * management: payload is ACKed as soon as it is copied into tcp_rx.
 */

#define TCP_RX_MAX      8192
#define TCP_MSS         1200

enum { TCP_CLOSED = 0, TCP_SYN_SENT = 1, TCP_ESTABLISHED = 2 };

static u8  tcpb[20 + TCP_MSS];
static u8  tcp_rx[TCP_RX_MAX];
static u32 tcp_rx_len = 0;
static int tcp_state = TCP_CLOSED;
static u32 tcp_rip = 0;
static u16 tcp_lport = 0, tcp_rport = 0;
static u32 tcp_snd_una = 0, tcp_snd_nxt = 0, tcp_rcv_nxt = 0;
static int tcp_closed_by_peer = 0, tcp_reset = 0;

static u16 tcp_chksum(u32 src, u32 dst, const u8* seg, u32 len)
{
    /* Pseudo-header must be transmitted/ summed byte-for-byte in network
     * order. Building a u32 host-word here silently swapped its bytes. */
    u8 pseudo[12];
    const u8* p;
    u32 sum = 0;

    pseudo[0]  = (u8)(src >> 24);
    pseudo[1]  = (u8)(src >> 16);
    pseudo[2]  = (u8)(src >> 8);
    pseudo[3]  = (u8)src;
    pseudo[4]  = (u8)(dst >> 24);
    pseudo[5]  = (u8)(dst >> 16);
    pseudo[6]  = (u8)(dst >> 8);
    pseudo[7]  = (u8)dst;
    pseudo[8]  = 0;
    pseudo[9]  = 6;                     /* TCP */
    pseudo[10] = (u8)(len >> 8);
    pseudo[11] = (u8)len;

    p = pseudo;
    for (u32 i = 0; i < 12; i += 2)
        sum += (u32)(((u32)p[i] << 8) | p[i + 1]);

    p = seg;
    for (u32 i = 0; i < len; i += 2)
    {
        u16 w = (u16)(((u32)p[i] << 8) |
                      (i + 1 < len ? (u32)p[i + 1] : 0u));
        sum += w;
    }

    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);

    return (u16)(~sum & 0xFFFF);
}

/* flags: bit 0 FIN, 1 SYN, 2 RST, 3 PSH, 4 ACK */
#define TCP_FIN 0x01
#define TCP_SYN 0x02
#define TCP_RST 0x04
#define TCP_PSH 0x08
#define TCP_ACK 0x10

static int tcp_send_seg(u8 flags, const u8* data, u32 len)
{
    if (len > TCP_MSS)
        return -1;

    n_zero(tcpb, 20);
    wr16(tcpb, tcp_lport);
    wr16(tcpb + 2, tcp_rport);
    wr32(tcpb + 4, tcp_snd_nxt);
    /* ACK field acknowledges the peer's sequence space, not our own. */
    wr32(tcpb + 8, tcp_rcv_nxt);
    tcpb[12] = 0x50;                    /* 20-byte header */
    tcpb[13] = flags;
    wr16(tcpb + 14, TCP_RX_MAX);
    wr16(tcpb + 16, 0);
    wr16(tcpb + 18, 0);

    if (len)
        n_copy(tcpb + 20, data, len);

    wr16(tcpb + 16, tcp_chksum(my_ip, tcp_rip, tcpb, 20 + len));
    return ip_send(tcp_rip, 6, tcpb, 20 + len);
}

static void tcp_send_ack(void)
{
    tcp_send_seg(TCP_ACK, 0, 0);
}

static void handle_tcp(const u8* ip, const u8* pl, u32 pn, u32 src)
{
    (void)ip;

    if (tcp_state == TCP_CLOSED || pn < 20)
        return;

    u32 off = (u32)(pl[12] >> 4) * 4;

    if (off < 20 || off > pn)
        return;

    u16 sport = rd16(pl);
    u16 dport = rd16(pl + 2);

    if (src != tcp_rip || sport != tcp_rport || dport != tcp_lport)
        return;

    if (pl[13] & TCP_RST)
    {
        tcp_reset = 1;
        return;
    }

    u32 seq = rd32(pl + 4);
    u32 ack = rd32(pl + 8);
    u8  flags = pl[13];

    if (tcp_chksum(src, my_ip, pl, pn) != 0)
        return;

    if ((flags & TCP_ACK) && tcp_snd_una < ack)
        tcp_snd_una = ack;

    if ((flags & TCP_SYN) && tcp_state == TCP_SYN_SENT)
    {
        tcp_rcv_nxt = seq + 1;
        tcp_snd_una = ack;
        /* The SYN consumed one sequence number. Without this the first data
         * segment is sent with the old ISN and the peer drops it. */
        tcp_snd_nxt = ack;
        tcp_state = TCP_ESTABLISHED;
        tcp_send_ack();
    }
    else if (tcp_state == TCP_ESTABLISHED)
    {
        u32 payload = pn - off;
        const u8* data = pl + off;

        if (payload > 0 && seq <= tcp_rcv_nxt)
        {
            u32 skip = tcp_rcv_nxt - seq;

            if (skip < payload)
            {
                u32 n = payload - skip;

                if (tcp_rx_len + n > TCP_RX_MAX)
                    n = TCP_RX_MAX - tcp_rx_len;

                n_copy(tcp_rx + tcp_rx_len, data + skip, n);
                tcp_rx_len += n;
                tcp_rcv_nxt += n;
            }
            tcp_send_ack();
        }

        if (flags & TCP_FIN)
        {
            tcp_rcv_nxt++;
            tcp_closed_by_peer = 1;
            tcp_send_ack();
        }
    }
}

static int tcp_connect(u32 ip, u16 port, u32 timeout_ms)
{
    tcp_state = TCP_SYN_SENT;
    tcp_rx_len = 0;
    tcp_reset = 0;
    tcp_closed_by_peer = 0;
    tcp_rip = ip;
    tcp_rport = port;
    tcp_lport = (u16)(49152 + (timer_us() & 0x3FFF));
    tcp_snd_nxt = (u32)timer_us();
    tcp_snd_una = tcp_snd_nxt;
    tcp_rcv_nxt = 0;

    u64 t = timer_ms();
    u64 next_syn = 0;

    while (tcp_state != TCP_ESTABLISHED && !tcp_reset &&
           timer_ms() - t < timeout_ms)
    {
        if (timer_ms() >= next_syn)
        {
            tcp_send_seg(TCP_SYN, 0, 0);
            next_syn = timer_ms() + 1500;
        }

        net_poll();
        __asm__ volatile ("pause");
    }

    return tcp_state == TCP_ESTABLISHED;
}

static int tcp_write(const char* data, u32 len)
{
    u32 sent = 0;

    while (sent < len)
    {
        u32 n = len - sent;
        u32 before;

        if (n > TCP_MSS)
            n = TCP_MSS;

        before = tcp_snd_una;
        if (tcp_send_seg(TCP_PSH | TCP_ACK, (const u8*)data + sent, n) < 0)
            return 0;

        tcp_snd_nxt += n;

        u64 t = timer_ms();
        while (tcp_snd_una < before + n && tcp_state == TCP_ESTABLISHED &&
               timer_ms() - t < 3000)
        {
            net_poll();
            __asm__ volatile ("pause");
        }

        sent += n;
    }

    return 1;
}

/* Returns bytes copied, 0 on timeout, -1 when the peer closed. */
static int tcp_read(u8* out, u32 max, u32 timeout_ms)
{
    u64 t = timer_ms();

    while (timer_ms() - t < timeout_ms)
    {
        if (tcp_reset)
            return -1;

        if (tcp_rx_len)
        {
            u32 n = tcp_rx_len < max ? tcp_rx_len : max;

            n_copy(out, tcp_rx, n);
            for (u32 i = n; i < tcp_rx_len; i++)
                tcp_rx[i - n] = tcp_rx[i];
            tcp_rx_len -= n;
            return (int)n;
        }

        if (tcp_closed_by_peer)
            return -1;

        net_poll();
        __asm__ volatile ("pause");
    }

    return 0;
}

static void tcp_close(void)
{
    if (tcp_state == TCP_ESTABLISHED)
    {
        tcp_send_seg(TCP_FIN | TCP_ACK, 0, 0);
        tcp_snd_nxt++;

        u64 t = timer_ms();
        while (!tcp_closed_by_peer && timer_ms() - t < 1000)
        {
            net_poll();
            __asm__ volatile ("pause");
        }
    }
    tcp_state = TCP_CLOSED;
}

static const struct { unsigned short vendor; unsigned short device; const char *name; } known_net_ids[] = {
    {0x10EC,0x8139,"Realtek RTL8139/810x Fast Ethernet"},
    {0x10EC,0x8136,"Realtek RTL8101/8102/8106E Fast Ethernet (TP-Link TG-3468/TF-3239 family)"},
    {0x10EC,0x8161,"Realtek RTL8161 Gigabit Ethernet"},
    {0x10EC,0x8167,"Realtek RTL8169/8167 Gigabit Ethernet"},
    {0x10EC,0x8168,"Realtek RTL8168/8111 Gigabit Ethernet (TP-Link TG-3468 family)"},
    {0x10EC,0x8169,"Realtek RTL8169 Gigabit Ethernet"},
    {0x10EC,0x8125,"Realtek RTL8125 2.5GbE (TP-Link TX201/TX401 family)"},
    {0x10EC,0x8126,"Realtek RTL8126 5GbE"},
    {0x10EC,0x8162,"Realtek RTL8168KB"},
    {0x10EC,0xC822,"Realtek RTL8822CE Wi-Fi"},
    {0x10EC,0xB822,"Realtek RTL8822BE Wi-Fi"},
    {0x8086,0x100E,"Intel 82540EM Gigabit (e1000)"},
    {0x8086,0x100F,"Intel 82545EM Gigabit (e1000)"},
    {0x8086,0x10D3,"Intel 82574L Gigabit (e1000)"},
    {0x8086,0x153A,"Intel I217-LM Gigabit (e1000)"},
    {0x8086,0x15A3,"Intel Ethernet Connection I218-V (e1000)"},
    {0x1022,0x2000,"AMD PCnet FAST III (Am79C973)"},
    {0x1022,0x2001,"AMD PCnet PCI II"},
    {0x1050,0x0940,"NE2000-compatible PCI Ethernet"},
    {0x1050,0x5A5A,"Winbond NE2000-compatible"},
    {0x1186,0x1300,"D-Link DFE-530TX (via-rhine compat)"},
    {0,0,0}
};

static const char *pci_vendor_name(unsigned short v)
{
    switch (v) {
        case 0x10EC: return "Realtek";
        case 0x8086: return "Intel";
        case 0x1022: return "AMD";
        case 0x1050: return "Winbond";
        case 0x1186: return "D-Link";
        case 0x14E4: return "Broadcom";
        case 0x1969: return "Qualcomm Atheros";
        case 0x168C: return "Atheros";
        case 0x10DE: return "NVIDIA";
        case 0x1AF4: return "Red Hat (virtio)";
        case 0x1234: return "QEMU";
        default: return "Unknown";
    }
}

static void net_detect_adapter_name(void)
{
    pci_dev_t list[64];
    int n = pci_scan(list, 64);
    net_detected_name[0] = 0;

    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < n; i++) {
            int is_eth = (list[i].class_code == 0x02 && list[i].subclass == 0x00);
            int is_wifi = (list[i].class_code == 0x02 && (list[i].subclass == 0x80 || list[i].subclass == 0x00));
            if (pass == 0 && !is_eth) continue;
            if (pass == 1 && list[i].class_code != 0x02) continue;

            const char *name = 0;
            for (int k = 0; known_net_ids[k].name; k++) {
                if (known_net_ids[k].vendor == list[i].vendor_id &&
                    known_net_ids[k].device == list[i].device_id) { name = known_net_ids[k].name; break; }
            }

            char buf[96];
            buf[0] = 0;
            if (name) {
                n_strcpy(buf, name, sizeof(buf));
            } else {
                n_strcpy(buf, pci_vendor_name(list[i].vendor_id), sizeof(buf));
                n_strcat(buf, " network controller ", sizeof(buf));
                n_strcat(buf, "(VID:", sizeof(buf));
                append_hex16(buf, sizeof(buf), list[i].vendor_id);
                n_strcat(buf, " DID:", sizeof(buf));
                append_hex16(buf, sizeof(buf), list[i].device_id);
                n_strcat(buf, ")", sizeof(buf));
            }

            {
                uint32_t subsys = pci_read32(list[i].bus, list[i].slot, list[i].func, 0x2C);
                uint16_t subsys_vendor = (uint16_t)(subsys & 0xFFFFu);
                uint16_t subsys_device = (uint16_t)(subsys >> 16);
                if (subsys_vendor == 0x7470u) {
                    n_strcat(buf, " [TP-Link sub:", sizeof(buf));
                    append_hex16(buf, sizeof(buf), subsys_device);
                    n_strcat(buf, "]", sizeof(buf));
                }
                (void)subsys_device;
            }

            n_strcpy(net_detected_name, buf, sizeof(net_detected_name));
            net_detected = 1;
            return;
        }
    }

    if (rtl8822_present()) {
        n_strcpy(net_detected_name, rtl8822_detected_name(), sizeof(net_detected_name));
        net_detected = 1;
        return;
    }

    n_strcpy(net_detected_name, "no PCI network adapter detected", sizeof(net_detected_name));
    net_detected = 1;
}

int net_detect(void)
{
    timer_init();
    net_detect_adapter_name();

    if (net_state == 1 && nic) return 1;

    static const nic_driver_t *drivers[] = {
        &e1000_driver,
        &rtl8125_driver,
        &rtl8169_driver,
        &rtl8139_driver,
        &ne2k_driver,
        &pcnet_driver,
        0
    };

    for (int i = 0; drivers[i]; i++) {
        if (drivers[i]->probe() == 0) {
            nic = drivers[i];
            n_copy(my_mac, nic->mac(), 6);
            net_state = 1;
            return 1;
        }
    }

    (void)rtl8822_present();
    return 0;
}

int net_is_ready(void) { return (net_state == 1 && nic) ? 1 : 0; }

const char *net_active_driver_name(void)
{
    if (net_state == 1 && nic && nic->name) return nic->name;
    if (rtl8822_present()) return "rtl8822 (wifi, no net stack)";
    return "none";
}

const char *net_detected_adapter_name(void)
{
    if (!net_detected) net_detect_adapter_name();
    return net_detected_name;
}

const unsigned char *net_mac_addr(void) { return my_mac; }

int net_link_status(void)
{
    if (net_state == 1 && nic) return nic->link_up() ? 1 : 0;
    return 0;
}

void net_format_mac(char *out, unsigned int out_sz)
{
    static const char hex[] = "0123456789abcdef";
    if (!out || out_sz < 18) { if (out && out_sz) out[0]=0; return; }
    const u8 *m = my_mac;
    int p = 0;
    for (int i = 0; i < 6; i++) {
        out[p++] = hex[(m[i] >> 4) & 0xF];
        out[p++] = hex[m[i] & 0xF];
        if (i < 5) out[p++] = ':';
    }
    out[p] = 0;
}

static int net_ensure(void)
{
    if (net_state == 1 && nic)
        return 1;

    timer_init();
    net_detect_adapter_name();

    static const nic_driver_t *drivers[] = {
        &e1000_driver,
        &rtl8125_driver,
        &rtl8169_driver,
        &rtl8139_driver,
        &ne2k_driver,
        &pcnet_driver,
        0
    };

    nic = 0;
    for (int i = 0; drivers[i]; i++)
    {
        int r = drivers[i]->probe();
        if (r == 0)
        {
            nic = drivers[i];
            break;
        }
    }

    if (!nic)
    {
        print_error("No supported network card found.\n");
        print("Detected adapter: "); print(net_detected_adapter_name()); print("\n");
        print("Supported wired drivers: Intel e1000, Realtek RTL8125/8126 (TP-Link TX201/TX401), RTL8169/8168/8111 (TP-Link TG-3468), RTL8139/810x (TP-Link TF-3239), NE2000, AMD PCnet\n");
        print("QEMU examples:\n");
        print("  -nic user,model=e1000\n");
        print("  -nic user,model=rtl8139\n");
        print("  -nic user,model=ne2k_pci\n");
        print("  -nic user,model=pcnet\n");
        if (rtl8822_present()) {
            print("Wi-Fi detected (no data path yet): ");
            print(rtl8822_detected_name()); print("\n");
        }
        print("(type 'lspci' to see what is attached)\n");
        return 0;
    }

    n_copy(my_mac, nic->mac(), 6);

    u64 t = timer_ms();

    while (!nic->link_up() && timer_ms() - t < 5000)
        __asm__ volatile ("pause");

    if (!nic->link_up())
    {
        print_error("Network link is down.\n");
        print("Driver: "); print(nic->name); print("\n");
        return 0;
    }

    for (int i = 0; i < ARP_N; i++)
        arp_ok[i] = 0;

    net_state = 1;

    print(nic->name);
    print(": ");
    print_mac(my_mac);
    print(", link up\n");

    return 1;
}

void net_info(void)
{
    net_detect();
    if (!net_ensure())
    {
        print("\n  Adapter: "); print(net_detected_adapter_name()); print("\n");
        print("  Driver:  "); print(net_active_driver_name()); print("\n");
        if (rtl8822_present()) {
            print("  Wi-Fi:   "); print(rtl8822_detected_name());
            print(rtl8822_initialized() ? " [pci initialized]" : " [detected]"); print("\n");
        }
        print("\n");
        return;
    }

    print("\n  Adapter: "); print(net_detected_adapter_name()); print("\n");
    print("  Driver:  "); print(nic->name); print("\n");
    print("  MAC:     "); print_mac(my_mac); print("\n");
    print("  Link:    "); print(nic->link_up() ? "up" : "down"); print("\n");
    print("  IP:      "); print_ip(my_ip); print("\n");
    print("  Mask:    "); print_ip(my_mask); print("\n");
    print("  GW:      "); print_ip(my_gw); print("\n");
    print("  DNS:     "); print_ip(my_dns); print("\n");
    if (rtl8822_present()) {
        print("  Wi-Fi:   "); print(rtl8822_detected_name());
        print(rtl8822_initialized() ? " [pci initialized]" : " [detected]"); print("\n");
    }
    print("\n");
}

static int parse_ip(const char* s, u32* out)
{
    u32 value = 0;

    for (int part = 0; part < 4; part++)
    {
        if (*s < '0' || *s > '9')
            return 0;

        u32 octet = 0;
        int digits = 0;

        while (*s >= '0' && *s <= '9')
        {
            octet = octet * 10 + (u32)(*s - '0');

            if (++digits > 3 || octet > 255)
                return 0;

            s++;
        }

        value = (value << 8) | octet;

        if (part < 3)
        {
            if (*s != '.')
                return 0;
            s++;
        }
    }

    if (*s != '\0')
        return 0;

    *out = value;
    return 1;
}

void net_ping(const char* arg)
{
    char host[128];
    u32 i = 0;

    while (*arg == ' ')
        arg++;

    while (*arg && *arg != ' ' && i < sizeof(host) - 1)
        host[i++] = *arg++;

    host[i] = '\0';

    if (host[0] == '\0')
    {
        print_error("Usage: ping <host or IP>\n");
        return;
    }

    if (!net_ensure())
        return;

    u32 target;

    if (!parse_ip(host, &target))
    {
        print("Resolving ");
        print(host);
        print("...\n");

        int r = dns_resolve(host, &target);

        if (r == 1)
        {
            print(host);
            print(" is ");
            print_ip(target);
            print("\n");
        }
        else if (r == 0)
        {
            print_error("Host not found: ");
            print_error(host);
            print("\n");
            return;
        }
        else if (r == -1)
        {
            print_error("Invalid host name.\n");
            return;
        }
        else
        {
            print_error("DNS server did not answer (");
            print_ip(my_dns);
            print(").\n");
            return;
        }
    }

    print("\nPinging ");
    print_ip(target);
    print(" with 32 bytes of data:\n");

    int received = 0;

    for (int n = 0; n < 4; n++)
    {
        ping_seq++;
        ping_got = 0;
        ping_err = 0;
        ping_waiting = 1;

        icmpb[0] = 8;
        icmpb[1] = 0;
        wr16(icmpb + 2, 0);
        wr16(icmpb + 4, PING_ID);
        wr16(icmpb + 6, ping_seq);

        for (int k = 0; k < 32; k++)
            icmpb[8 + k] = (u8)('a' + (k % 23));

        wr16(icmpb + 2, cksum(icmpb, 40));

        u64 sent_us = timer_us();

        if (ip_send(target, 1, icmpb, 40) < 0)
        {
            ping_waiting = 0;
            print_error("No ARP reply: that address is not on the network.\n");
            return;
        }

        u64 t = timer_ms();

        while (!ping_got && !ping_err && timer_ms() - t < 2000)
        {
            net_poll();
            __asm__ volatile ("pause");
        }

        ping_waiting = 0;

        if (ping_got)
        {
            received++;
            print("Reply from ");
            print_ip(ping_from);
            print(": bytes=32 time=");
            print_ms(ping_rx_us >= sent_us ? ping_rx_us - sent_us : 0);
            print("ms TTL=");
            print_int(ping_ttl);
            print("\n");
        }
        else if (ping_err)
        {
            print_error("Destination unreachable (ICMP type ");
            print_int(ping_err >> 8);
            print(", code ");
            print_int(ping_err & 0xFF);
            print(").\n");
        }
        else
        {
            print_error("Request timed out.\n");
        }

        while (timer_us() - sent_us < 1000000ull)
        {
            net_poll();
            __asm__ volatile ("pause");
        }
    }

    print("\nSent 4, received ");
    print_int(received);
    print(", lost ");
    print_int(4 - received);
    print("\n\n");

    if (received == 0)
    {
        print("No replies. In QEMU user networking, try:\n");
        print("  ping 10.0.2.2   (gateway)\n");
        print("  ping 10.0.2.3   (DNS)\n");
        print("External hosts may not respond to ICMP in usernet mode.\n");
    }
}

/* get -html "http://host[:port]/path" - fetch a page over plain HTTP. */
void net_http_get(const char* args)
{
    char url[256];
    char host[128];
    char path[192];
    u32 i = 0, host_len = 0, path_len = 0;
    u16 port = 80;
    u32 ip = 0;
    u8  chunk[1024];
    char request[512];
    u32 request_len = 0;
    u32 printed = 0;
    int in_headers = 1;
    int newlines = 0;
    int timed_out = 0;

    while (*args == ' ' || *args == '\t') args++;

    if (strncmp(args, "-html", 5) == 0 &&
        (args[5] == 0 || args[5] == ' ' || args[5] == '\t' || args[5] == '"'))
    {
        args += 5;
        while (*args == ' ' || *args == '\t') args++;
    }

    if (*args == '"' || *args == '\'')
    {
        char quote = *args++;
        while (*args && *args != quote && i < sizeof(url) - 1)
            url[i++] = *args++;
    }
    else
    {
        while (*args && *args != ' ' && *args != '\t' && i < sizeof(url) - 1)
            url[i++] = *args++;
    }
    url[i] = '\0';

    if (url[0] == '\0')
    {
        print_error("Usage: get -html \"http://example.com\"\n");
        return;
    }

    if (strncmp(url, "http://", 7) != 0)
    {
        if (strncmp(url, "https://", 8) == 0)
            print_error("get: HTTPS is not supported yet (HTTP only).\n");
        else
            print_error("get: only http:// URLs are supported.\n");
        return;
    }

    const char* p = url + 7;
    while (*p && *p != '/' && *p != ':' && host_len < sizeof(host) - 1)
        host[host_len++] = *p++;
    host[host_len] = '\0';

    if (host_len == 0)
    {
        print_error("get: missing host name.\n");
        return;
    }

    if (*p == ':')
    {
        u32 v = 0;
        p++;
        while (*p >= '0' && *p <= '9')
        {
            v = v * 10 + (u32)(*p - '0');
            if (v > 65535) break;
            p++;
        }
        if (v == 0 || v > 65535)
        {
            print_error("get: invalid port.\n");
            return;
        }
        port = (u16)v;
    }

    if (*p == '/')
    {
        while (*p && path_len < sizeof(path) - 1)
            path[path_len++] = *p++;
    }
    if (path_len == 0)
    {
        path[0] = '/';
        path_len = 1;
    }
    path[path_len] = '\0';

    if (!net_ensure())
        return;

    if (!parse_ip(host, &ip))
    {
        print("Resolving ");
        print(host);
        print("...\n");

        int r = dns_resolve(host, &ip);

        if (r != 1)
        {
            if (r == 0)
                print_error("get: host not found.\n");
            else
                print_error("get: DNS lookup failed.\n");
            return;
        }
    }

    if (!tcp_connect(ip, port, 6000))
    {
        print_error("get: cannot connect to ");
        print_ip(ip);
        print_error(".\n");
        return;
    }

    const char* req_head = "GET ";
    const char* req_mid = " HTTP/1.0\r\nHost: ";
    const char* req_tail = "\r\nUser-Agent: NwOS/2.0\r\nConnection: close\r\n\r\n";

    n_copy((u8*)request + request_len, (const u8*)req_head, n_len(req_head));
    request_len += n_len(req_head);
    n_copy((u8*)request + request_len, (const u8*)path, path_len);
    request_len += path_len;
    n_copy((u8*)request + request_len, (const u8*)req_mid, n_len(req_mid));
    request_len += n_len(req_mid);
    n_copy((u8*)request + request_len, (const u8*)host, host_len);
    request_len += host_len;
    n_copy((u8*)request + request_len, (const u8*)req_tail, n_len(req_tail));
    request_len += n_len(req_tail);

    if (!tcp_write(request, request_len))
    {
        print_error("get: connection lost while sending request.\n");
        tcp_close();
        return;
    }

    print("\n");

    for (;;)
    {
        int n = tcp_read(chunk, sizeof(chunk), 10000);

        if (n <= 0)
        {
            if (n == 0) timed_out = 1;
            break;
        }

        for (int k = 0; k < n; k++)
        {
            u8 c = chunk[k];

            if (in_headers)
            {
                if (c == '\n')
                {
                    if (++newlines >= 2)
                        in_headers = 0;
                }
                else if (c != '\r')
                {
                    newlines = 0;
                }
                continue;
            }

            if (printed++ >= 65536)
                break;

            putchar_os((char)c);
        }

        if (printed >= 65536)
            break;
    }

    if (in_headers)
        print_error("get: no HTTP response received.\n");
    else
        print("\n");

    if (timed_out)
        print("get: connection timed out.\n");

    tcp_close();
}

void net_lspci(void)
{
    pci_dev_t list[32];
    int n = pci_scan(list, 32);

    print("\n");

    for (int i = 0; i < n; i++)
    {
        print_hex(list[i].bus, 2);
        putchar_os(':');
        print_hex(list[i].slot, 2);
        putchar_os('.');
        print_hex(list[i].func, 1);
        print("  ");
        print_hex(list[i].vendor_id, 4);
        putchar_os(':');
        print_hex(list[i].device_id, 4);
        print("  ");

        switch (list[i].class_code)
        {
            case 0x01: print("storage");   break;
            case 0x02: print("network");   break;
            case 0x03: print("display");   break;
            case 0x06: print("bridge");    break;
            default:
                print("class ");
                print_hex(list[i].class_code, 2);
                break;
        }

        print("\n");
    }

    print("\n");
}
