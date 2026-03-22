/* GNU Mailutils -- a suite of utilities for electronic mail
   Copyright (C) 2011-2025 Free Software Foundation, Inc.

   This library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 3 of the License, or (at your option) any later version.

   This library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General
   Public License along with this library.  If not, see
   <http://www.gnu.org/licenses/>. */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <string.h>
#include <stdlib.h>
#include <mailutils/cidr.h>
#include <mailutils/errno.h>

static int
_mu_sockaddr_to_bytes (struct sockaddr const *sa, unsigned char *bytes,
		       int *family)
{
  void *buf;
  int fml;
  int len;

  switch (sa->sa_family)
    {
    case AF_INET:
      fml = AF_INET;
      len = 4;
      buf = &(((struct sockaddr_in*)sa)->sin_addr.s_addr);
      break;

#ifdef MAILUTILS_IPV6
    case AF_INET6:
      {
	struct in6_addr *in6p = &(((struct sockaddr_in6*)sa)->sin6_addr);
	if (IN6_IS_ADDR_V4MAPPED (in6p))
	  {
	    fml = AF_INET;
	    len = 4;
	    buf = &in6p->s6_addr[12];
	  }
	else
	  {
	    fml = AF_INET6;
	    len = 16;
	    buf = in6p;
	  }
      }
      break;
#endif

    default:
      return 0;
    }

  memcpy (bytes, buf, len);
  if (family)
    *family = fml;

  return len;
}

int
mu_cidr_from_sockaddr (struct mu_cidr *cidr, const struct sockaddr *sa)
{
  unsigned char address[MU_INADDR_BYTES];
  int len;
  int family;
  int i;

  len = _mu_sockaddr_to_bytes (sa, address, &family);
  if (len == 0)
    return MU_ERR_FAMILY;
  cidr->family = family;
  cidr->len = len;
  memcpy (cidr->address, address, sizeof (cidr->address));
  for (i = 0; i < MU_INADDR_BYTES; i++)
    cidr->netmask[i] = 0xff;
  return 0;
}
