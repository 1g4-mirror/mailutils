/* GNU Mailutils -- a suite of utilities for electronic mail
   Copyright (C) 1999-2026 Free Software Foundation, Inc.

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

#include <config.h>
#include <stdlib.h>
#include <mailutils/types.h>
#include <mailutils/message.h>
#include <mailutils/mime.h>
#include <mailutils/errno.h>
#include <mailutils/sys/message.h>

int
mu_message_get_mime_preamble (mu_message_t msg, mu_stream_t *pstr)
{
  if (msg == NULL || pstr == NULL)
    return EINVAL;
  if (msg->mime == NULL)
    {
      int status = mu_mime_create (&msg->mime, msg, 0);
      if (status)
	return status;
    }
  return mu_mime_get_preamble (msg->mime, pstr);
}

int
mu_message_get_mime_postamble (mu_message_t msg, mu_stream_t *pstr)
{
  if (msg == NULL || pstr == NULL)
    return EINVAL;
  if (msg->mime == NULL)
    {
      int status = mu_mime_create (&msg->mime, msg, 0);
      if (status)
	return status;
    }
  return mu_mime_get_postamble (msg->mime, pstr);
}
