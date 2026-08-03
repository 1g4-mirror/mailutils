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

int
main (int argc, char **argv)
{
  mu_stream_t instr, str;
  mu_message_t msg;
  int postamble = 0;
  
  struct mu_option options[] = {
    { "postamble", 'p', NULL, MU_OPTION_DEFAULT,
      "read MIME postamble", mu_c_incr, &postamble },
    { NULL }
  };
  
  mu_set_program_name (argv[0]);
  mu_cli_simple (argc, argv,
		 MU_CLI_OPTION_PROG_DOC, "Reads first message from FILE and "
		 "extracts its MIME preamble.",
		 MU_CLI_OPTION_PROG_ARGS, "FILE",
		 MU_CLI_OPTION_RETURN_ARGC, &argc,
		 MU_CLI_OPTION_RETURN_ARGV, &argv,
		 MU_CLI_OPTION_OPTIONS, options,
		 MU_CLI_OPTION_END);

  if (argc != 1)
    {
      mu_error ("required argument missing");
      return 2;
    }

  mu_stdstream_setup (MU_STDSTREAM_RESET_NONE);

  MU_ASSERT (mu_file_stream_create (&instr, argv[0], MU_STREAM_READ));  
  MU_ASSERT (mu_stream_to_message (instr, &msg));
  if (postamble)
    MU_ASSERT (mu_message_get_mime_postamble (msg, &str));
  else
    MU_ASSERT (mu_message_get_mime_preamble (msg, &str));
  mu_stream_copy (mu_strout, str, 0, NULL);
  mu_stream_unref (str);
  return 0;
}

  
