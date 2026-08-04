/* GNU Mailutils -- a suite of utilities for electronic mail
   Copyright (C) 2026 Free Software Foundation, Inc.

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

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif
#include <mailutils/mailutils.h>

static int
print_part (mu_message_t msg, struct mu_mime_descend const *desc, void *data)
{
  mu_coord_t crd;
  char *str;
  mu_header_t hdr;
  size_t n;
  char const *s;
  int rc;
  
  MU_ASSERT (mu_mime_descend_coord (desc, &crd));
  str = mu_coord_string (crd);
  printf ("% 2d %s", desc->depth, str);
  if (desc->content_type)
    printf (" %s/%s", desc->content_type->type, desc->content_type->subtype);
  else
    printf (" N/A");

  MU_ASSERT (mu_message_size (msg, &n));
  printf (" %zu", n);
  MU_ASSERT (mu_message_lines (msg, &n));
  printf (" %zu", n);

  MU_ASSERT (mu_message_get_header (msg, &hdr));
  rc = mu_header_sget_value (hdr, MU_HEADER_SUBJECT, &s);
  switch (rc)
    {
    case 0:
      printf (" \"%s\"", s);
      break;

    case MU_ERR_NOENT:
      printf (" N/A");
      break;

    default:
      mu_diag_funcall (MU_DIAG_CRIT, "mu_header_sget_value",
		       MU_HEADER_SUBJECT, rc);
      abort ();
    }
  putchar ('\n');
  return 0;
}

int
main (int argc, char **argv)
{
  mu_stream_t instr, str;
  mu_message_t msg;

  mu_set_program_name (argv[0]);
  mu_cli_simple (argc, argv,
		 MU_CLI_OPTION_PROG_DOC, "Scans MIME message.",
		 MU_CLI_OPTION_PROG_ARGS, "FILE",
		 MU_CLI_OPTION_RETURN_ARGC, &argc,
		 MU_CLI_OPTION_RETURN_ARGV, &argv,
		 MU_CLI_OPTION_END);

  if (argc != 1)
    {
      mu_error ("required argument missing");
      return 2;
    }

  mu_stdstream_setup (MU_STDSTREAM_RESET_NONE);

  MU_ASSERT (mu_file_stream_create (&instr, argv[0], MU_STREAM_READ));  
  MU_ASSERT (mu_stream_to_message (instr, &msg));
  MU_ASSERT (mu_message_mime_descend (msg, NULL, print_part, NULL, NULL));

  return 0;
}

  
