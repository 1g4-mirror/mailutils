/* GNU Mailutils -- a suite of utilities for electronic mail
   Copyright (C) 2026 Free Software Foundation, Inc.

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
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <mailutils/mailutils.h>

int string;
int decode;

struct mu_option options[] = {
  { "string", 's', NULL, MU_OPTION_DEFAULT,
    "treat argument as a string", mu_c_incr, &string },
  { "decode", 'd', NULL, MU_OPTION_DEFAULT,
    "decode data", mu_c_incr, &decode },
  MU_OPTION_END
};

int
main (int argc, char **argv)
{
  size_t inlen, outlen;
  unsigned char *input, *output;
  int rc;

  mu_cli_simple (argc, argv,
		 MU_CLI_OPTION_OPTIONS, options,
		 MU_CLI_OPTION_PROG_DOC, "tests mu_base64_encode and mu_base64_decode functions",
		 MU_CLI_OPTION_PROG_ARGS, "DATA",
		 MU_CLI_OPTION_RETURN_ARGC, &argc,
		 MU_CLI_OPTION_RETURN_ARGV, &argv,
		 MU_CLI_OPTION_END);

  if (argc != 1)
    {
      mu_error ("bad number of arguments");
      return 64;
    }

  if (string)
    {
      input = (unsigned char *) argv[0];
      inlen = strlen ((char*) input);
    }
  else
    {
      mu_stream_t tmp, instr;
      mu_transport_t trans[2];
      mu_off_t size;
      size_t nln;

      MU_ASSERT (mu_file_stream_create (&instr, argv[0], MU_STREAM_READ));
      MU_ASSERT (mu_memory_stream_create (&tmp, MU_STREAM_RDWR));
      MU_ASSERT (mu_stream_copy (tmp, instr, 0, NULL));
      MU_ASSERT (mu_stream_size (tmp, &size));
      assert (size <= (size_t)-1);
      MU_ASSERT (mu_stream_ioctl (tmp, MU_IOCTL_TRANSPORT, MU_IOCTL_OP_GET,
				  trans));
      input = mu_alloc (size);
      inlen = size;
      if (!(decode &&
	    (nln = mu_mem_c_count ((char const *)trans[0], '\n', size)) > 0))
	memcpy (input, (char*)trans[0], size);
      else
	{
	  char *p = (char*) input;
	  char const *q = (char const *)trans[0];
	  size_t nleft = inlen;
	  while (nleft)
	    {
	      char *r = memchr (q, '\n', nleft);
	      size_t n;
	      if (r)
		n = r - q;
	      else
		n = nleft;
	      memcpy (p, q, n);
	      p += n;
	      q += n;
	      nleft -= n;
	      if (nleft)
		{
		  q++;
		  nleft--;
		}
	    }
	  inlen -= nln;
	}
      mu_stream_destroy (&tmp);
      mu_stream_destroy (&instr);
    }

  rc = (decode ? mu_base64_decode : mu_base64_encode)
	   (input, inlen, &output, &outlen);
  if (rc)
    {
      mu_diag_funcall (MU_DIAG_ERROR,
		       decode ? "mu_base64_decode" : "mu_base64_encode",
		       NULL, rc);
      return 1;
    }

  if (fwrite (output, 1, outlen, stdout) != outlen)
    {
      mu_error ("write error: %s", strerror (errno));
      return 2;
    }

  return 0;
}
