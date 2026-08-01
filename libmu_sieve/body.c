/* body.c -- "body" Sieve test (RFC 5173).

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

/* Written by Mario Fetka. */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <sieve-priv.h>
#include <mailutils/message.h>
#include <mailutils/header.h>
#include <mailutils/body.h>
#include <mailutils/stream.h>
#include <mailutils/filter.h>
#include <mailutils/util.h>
#include <mailutils/cctype.h>

/* Bound how much part content a single body test will read, so a
   pathological or malicious message cannot force unbounded memory use
   while evaluating a script. */
#define MU_SIEVE_BODY_TEST_MAX (10 * 1024 * 1024)

enum body_mode { BODY_RAW, BODY_TEXT, BODY_CONTENT };

struct body_texts
{
  char **item;
  size_t count;
  size_t cap;
};

static int
body_texts_add (struct body_texts *texts, char *text)
{
  if (!text)
    return 0;
  if (texts->count == texts->cap)
    {
      size_t newcap = texts->cap ? texts->cap * 2 : 4;
      char **resized = realloc (texts->item, newcap * sizeof (*resized));
      if (!resized)
	{
	  free (text);
	  return ENOMEM;
	}
      texts->item = resized;
      texts->cap = newcap;
    }
  texts->item[texts->count++] = text;
  return 0;
}

static char *
stream_slurp (mu_stream_t stream)
{
  size_t cap = 8192, total = 0;
  char *buf = malloc (cap);
  if (!buf)
    return NULL;
  for (;;)
    {
      size_t n = 0;
      if (total == cap)
	{
	  size_t newcap;
	  char *resized;
	  if (cap >= MU_SIEVE_BODY_TEST_MAX)
	    break;
	  newcap = cap * 2;
	  if (newcap > MU_SIEVE_BODY_TEST_MAX)
	    newcap = MU_SIEVE_BODY_TEST_MAX;
	  resized = realloc (buf, newcap + 1);
	  if (!resized)
	    break;
	  buf = resized;
	  cap = newcap;
	}
      if (mu_stream_read (stream, buf + total, cap - total, &n) || n == 0)
	break;
      total += n;
    }
  buf[total] = 0;
  return buf;
}

/* Get the parsed Content-Type of 'part'; defaults to text/plain per
   RFC 2045 5.2 when the header is absent or unparsable. Returns true
   and sets both output strings (caller frees) on success. */
static int
part_content_type (mu_message_t part, char **type, char **subtype)
{
  mu_header_t header;
  char *value = NULL;
  mu_content_type_t ct = NULL;
  int rc;

  *type = *subtype = NULL;
  if (mu_message_get_header (part, &header))
    return 0;
  if (mu_header_aget_value_unfold (header, MU_HEADER_CONTENT_TYPE, &value)
      || !value || !*value)
    {
      free (value);
      *type = strdup ("text");
      *subtype = strdup ("plain");
      return *type && *subtype;
    }
  rc = mu_content_type_parse (value, NULL, &ct);
  free (value);
  if (rc || !ct)
    {
      *type = strdup ("text");
      *subtype = strdup ("plain");
      return *type && *subtype;
    }
  *type = strdup (ct->type ? ct->type : "text");
  *subtype = strdup (ct->subtype ? ct->subtype : "plain");
  mu_content_type_destroy (&ct);
  return *type && *subtype;
}

/* RFC 5173 5.2: a content-types list entry is either "type/subtype" (an
   exact match) or a bare "type" (matches any subtype); an empty string
   entry, or an empty list, matches any part. */
static int
content_type_matches (const char *type, const char *subtype,
		      mu_sieve_value_t *content_types, mu_sieve_machine_t mach)
{
  size_t i;
  if (!content_types || content_types->v.list.count == 0)
    return 1;
  for (i = 0; i < content_types->v.list.count; i++)
    {
      char *want = mu_sieve_string (mach, &content_types->v.list, i);
      char *slash;
      if (!*want)
	return 1;
      slash = strchr (want, '/');
      if (slash)
	{
	  size_t typelen = (size_t) (slash - want);
	  if (strlen (type) == typelen && !strncasecmp (type, want, typelen)
	      && !strcasecmp (subtype, slash + 1))
	    return 1;
	}
      else if (!strcasecmp (type, want))
	return 1;
    }
  return 0;
}

/* Read 'part's body, decoding a base64 or quoted-printable
   Content-Transfer-Encoding.  Other/absent encodings (7bit, 8bit,
   binary) need no decoding. */
static char *
decode_part_body (mu_message_t part)
{
  mu_body_t body;
  mu_stream_t stream;
  mu_header_t header;
  char *encoding = NULL;
  char *text;

  if (mu_message_get_body (part, &body)
      || mu_body_get_streamref (body, &stream))
    return NULL;

  if (mu_message_get_header (part, &header) == 0)
    mu_header_aget_value_unfold (header, MU_HEADER_CONTENT_TRANSFER_ENCODING,
				 &encoding);
  if (encoding)
    {
      char *p;
      for (p = encoding; *p; p++)
	*p = (char) mu_tolower ((unsigned char) *p);
      if (!strcmp (encoding, "base64") || !strcmp (encoding, "quoted-printable"))
	{
	  mu_stream_t filtered = NULL;
	  if (mu_filter_create (&filtered, stream, encoding,
				MU_FILTER_DECODE, MU_FILTER_READ) == 0)
	    {
	      mu_stream_unref (stream);
	      stream = filtered;
	    }
	}
      free (encoding);
    }

  text = stream_slurp (stream);
  mu_stream_unref (stream);
  return text;
}

static int
collect_body_parts (mu_message_t message, enum body_mode mode,
		    mu_sieve_value_t *content_types, mu_sieve_machine_t mach,
		    struct body_texts *texts)
{
  int ismime = 0;
  size_t nparts, i;

  if (mode == BODY_RAW)
    {
      mu_body_t body;
      mu_stream_t stream;
      char *text;
      if (mu_message_get_body (message, &body)
	  || mu_body_get_streamref (body, &stream))
	return 0;
      text = stream_slurp (stream);
      mu_stream_unref (stream);
      return body_texts_add (texts, text);
    }

  if (mu_message_is_multipart (message, &ismime) || !ismime)
    {
      char *type = NULL, *subtype = NULL;
      int use;

      part_content_type (message, &type, &subtype);
      if (mode == BODY_TEXT)
	use = type && !strcasecmp (type, "text");
      else
	use = content_type_matches (type ? type : "text",
				    subtype ? subtype : "plain",
				    content_types, mach);
      if (use)
	{
	  char *text = (mode == BODY_TEXT)
			 ? decode_part_body (message)
			 : NULL;
	  if (mode != BODY_TEXT)
	    {
	      mu_body_t body;
	      mu_stream_t stream;
	      if (!mu_message_get_body (message, &body)
		  && !mu_body_get_streamref (body, &stream))
		{
		  text = stream_slurp (stream);
		  mu_stream_unref (stream);
		}
	    }
	  free (type);
	  free (subtype);
	  return body_texts_add (texts, text);
	}
      free (type);
      free (subtype);
      return 0;
    }

  if (mu_message_get_num_parts (message, &nparts))
    return 0;
  for (i = 1; i <= nparts; i++)
    {
      mu_message_t part;
      int rc;
      if (mu_message_get_part (message, i, &part))
	continue;
      rc = collect_body_parts (part, mode, content_types, mach, texts);
      if (rc)
	return rc;
    }
  return 0;
}

static int
retrieve_body_part (void *item, void *data, size_t idx, char **pval)
{
  struct body_texts *texts = data;
  (void) item;
  if (idx >= texts->count)
    return MU_ERR_NOENT;
  *pval = strdup (texts->item[idx]);
  return *pval ? 0 : ENOMEM;
}

static mu_sieve_tag_def_t body_transform_tags[] = {
  { "raw", SVT_VOID },
  { "content", SVT_STRING_LIST },
  { "text", SVT_VOID },
  { NULL }
};

static mu_sieve_tag_def_t body_match_tags[] = {
  { "is", SVT_VOID },
  { "contains", SVT_VOID },
  { "matches", SVT_VOID },
  { "regex", SVT_VOID },
  { "comparator", SVT_STRING },
  { NULL }
};

mu_sieve_tag_group_t mu_i_sv_body_tag_groups[] = {
  { body_transform_tags, NULL },
  { body_match_tags, mu_sieve_match_part_checker },
  { NULL }
};

mu_sieve_data_type mu_i_sv_body_req_args[] = {
  SVT_STRING_LIST,
  SVT_VOID
};

int
sieve_test_body (mu_sieve_machine_t mach)
{
  mu_sieve_value_t *keys = mu_sieve_get_arg_untyped (mach, 0);
  mu_sieve_value_t *content_types;
  enum body_mode mode = BODY_TEXT;
  struct body_texts texts;
  size_t i;
  int rc;

  memset (&texts, 0, sizeof (texts));

  if (mu_sieve_get_tag (mach, "raw", SVT_VOID, NULL))
    mode = BODY_RAW;
  content_types = mu_sieve_get_tag_untyped (mach, "content");
  if (content_types)
    mode = BODY_CONTENT;

  collect_body_parts (mach->msg, mode, content_types, mach, &texts);

  rc = mu_sieve_vlist_compare (mach, keys, keys, retrieve_body_part, NULL,
			       &texts);

  for (i = 0; i < texts.count; i++)
    free (texts.item[i]);
  free (texts.item);

  return rc;
}
