/* SPDX-License-Identifier: MIT */
#ifndef OFP_AMIGA_TLS_H
#define OFP_AMIGA_TLS_H
/* Fixed diagnostics contain no request data, names or credentials. */
enum { AT_STACK=10, AT_DNS, AT_MASTER, AT_API, AT_LIBRARY, AT_INIT,
       AT_CERTS, AT_CONNECT, AT_VERIFY, AT_IO };
static inline const char *amiga_tls_message(int code)
{
    switch (code < 0 ? -code : code) {
    case AT_STACK: return "TCP/IP unavailable. Start your network stack.";
    case AT_DNS: return "Cannot resolve account host. Check DNS/network.";
    case AT_MASTER: return "AmiSSL master missing. Install AmiSSL 4.10+ (4.x).";
    case AT_API: return "AmiSSL 4.10+ API unavailable. Install the 4.x libraries.";
    case AT_LIBRARY: return "AmiSSL library missing. Install its matching CPU version.";
    case AT_INIT: return "Cannot initialise AmiSSL. Check its installation.";
    case AT_CERTS: return "CA certificates unavailable. Check AmiSSL:Certs.";
    case AT_CONNECT: return "HTTPS host unreachable. Check network/firewall.";
    case AT_VERIFY: return "TLS verification failed. Check certificates and clock.";
    case AT_IO: return "HTTPS response failed. Check connection and retry.";
    default: return "Public service unavailable. Press F5 to retry.";
    }
}
#endif
