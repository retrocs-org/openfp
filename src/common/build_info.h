/* SPDX-License-Identifier: MIT */
#ifndef OFP_BUILD_INFO_H
#define OFP_BUILD_INFO_H
#ifndef OFP_VERSION
#define OFP_VERSION "0.1"
#endif
#ifndef OFP_SOURCE_REVISION
#define OFP_SOURCE_REVISION "unknown-source"
#endif
/* Source identity is diagnostic only: it never changes protocol or rules. */
#define OFP_BUILD_LABEL OFP_VERSION " / " OFP_SOURCE_REVISION
#endif
