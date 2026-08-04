/* GNU Mailutils -- a suite of utilities for electronic mail
   Copyright (C) 2009-2026 Free Software Foundation, Inc.

   GNU Mailutils is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3, or (at your option)
   any later version.

   GNU Mailutils is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with GNU Mailutils.  If not, see <http://www.gnu.org/licenses/>. */

#include "mail.h"

static int
format_param (char const *name, void *item, void *data)
{
  mu_stream_t str = data;
  struct mu_mime_param *p = item;
  mu_stream_printf (str, "; %s=\"%s\"", name, p->value);
  return 0;
}

int
format_content_type (mu_content_type_t ct, mu_stream_t str)
{
  if (!ct)
    return mu_stream_printf (str, "%s/%s", "text", "plain");

  mu_stream_printf (str, "%s/%s", ct->type, ct->subtype);
  if (ct->param)
    mu_assoc_foreach (ct->param, format_param, str);
  return 0;
}

static int
show_part (mu_message_t msg, struct mu_mime_descend const *desc,
	   void *data)
{
  msgset_t *msgset = data;
  msgset_t *partset;
  mu_coord_t crd;
  char *msp;
  size_t size;
  enum { TYPE_WIDTH = 25 };

  if (mu_mime_descend_coord (desc, &crd))
    mu_alloc_die ();
  partset = msgset_compose (msgset, crd, 1);
  free (crd);
  msp = msgset_str (partset);
  msgset_free (partset);
  mu_printf ("%-16s ", msp);
  free (msp);

  format_content_type (desc->content_type, mu_strout);
  
  mu_message_size (msg, &size);
  if (size < 1024)
    mu_printf (" %4lu", (unsigned long) size);
  else if (size < 1024*1024)
    mu_printf ("%4luK", (unsigned long) size / 1024);
  else
    mu_printf ("%4luM", (unsigned long) size / 1024 / 1024);
  mu_printf ("\n");
  return 0;
}

static int
show_struct (msgset_t *msgset, mu_message_t msg, void *data)
{
  mu_message_mime_descend (msg, NULL, show_part, NULL, msgset);

    /* Mark enclosing message as read */
  if (mu_mailbox_get_message (mbox, msgset_msgno (msgset), &msg) == 0)
    util_mark_read (msg);

  return 0;
}

int
mail_struct (int argc, char **argv)
{
  return util_foreach_msg (argc, argv,
			   MSG_NODELETED|MSG_SILENT,
			   show_struct, NULL);
}
