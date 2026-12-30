/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BLACKHOLE_APP_CFG_H
#define BLACKHOLE_APP_CFG_H

/* Keep assert messages and line numbers, without embedding absolute paths
 * from each developer's CMSIS pack installation in the release firmware. */
#if defined(__clang__) && defined(__FILE_NAME__)
#   pragma clang diagnostic push
#   pragma clang diagnostic ignored "-Wbuiltin-macro-redefined"
#   define __FILE__ __FILE_NAME__
#   pragma clang diagnostic pop
#endif

#endif
