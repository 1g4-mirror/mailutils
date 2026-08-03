/* GNU Mailutils -- a suite of utilities for electronic mail
   Copyright (C) 2011-2026 Free Software Foundation, Inc.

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
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <string.h>
#include <stdlib.h>
#include <mailutils/cidr.h>
#include <mailutils/errno.h>
#include <mailutils/sockaddr.h>

static void
masklen_to_netmask (unsigned char *buf, size_t len, size_t masklen)
{
  int i, cnt;

  cnt = masklen / 8;
  for (i = 0; i < cnt; i++)
    buf[i] = 0xff;
  if (i == MU_INADDR_BYTES)
    return;
  cnt = 8 - masklen % 8;
  buf[i++] = (0xff >> cnt) << cnt;
  for (; i < MU_INADDR_BYTES; i++)
    buf[i] = 0;
}

int
mu_cidr_from_string (struct mu_cidr *pcidr, const char *str)
{
  int rc;
  char ipbuf[41];
  struct mu_cidr cidr;
  char *p;
  size_t len;
  struct addrinfo hints, *res;
  
  p = strchr (str, '/');
  if (p)
    len = p - str;
  else
    len = strlen (str);

  if (len > sizeof (ipbuf))
    return MU_ERR_BUFSPACE;
  
  memcpy (ipbuf, str, len);
  ipbuf[len] = 0;

  memset (&hints, 0, sizeof (hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_flags = AI_NUMERICHOST;

  rc = getaddrinfo (ipbuf, NULL, &hints, &res);
  if (rc)
    return MU_ERR_FAILURE;

  rc = mu_cidr_from_sockaddr (&cidr, res->ai_addr);
  freeaddrinfo (res);
  if (rc)
    return rc;

  if (p)
    {
      char *end;
      unsigned long masklen;
      
      p++;

      masklen = strtoul (p, &end, 10);
      if (*end == 0)
	masklen_to_netmask (cidr.netmask, cidr.len, masklen);
      else
	{
	  struct mu_cidr c;
	  rc = getaddrinfo (p, NULL, &hints, &res);
	  if (rc)
	    return MU_ERR_FAILURE;
	  rc = mu_cidr_from_sockaddr (&c, res->ai_addr);
	  freeaddrinfo (res);
	  if (rc)
	    return rc;
	  if (cidr.family != c.family)
	    return MU_ERR_FAMILY;
	  memcpy (cidr.netmask, c.address, c.len);
	}
    }
  else
    masklen_to_netmask (cidr.netmask, cidr.len, cidr.len * 8);

  /* Mask out extra bits, to ensure correct first IP. */
  for (len = cidr.len; len > 0 && cidr.netmask[len-1] != 0xff; len--)
    cidr.address[len-1] &= cidr.netmask[len-1];

  memcpy (pcidr, &cidr, sizeof (*pcidr));
  return 0;
}

