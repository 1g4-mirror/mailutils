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
#include <mailutils/mime.h>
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
  mu_stream_t *item;
  size_t count;
  size_t cap;
};

static int
body_texts_add (struct body_texts *texts, mu_stream_t str)
{
  if (str)
    {
      if (texts->count == texts->cap)
	texts->item = mu_2nrealloc (texts->item, &texts->cap, 1);
      texts->item[texts->count++] = str;
    }
  return 0;
}

static void
body_texts_free (struct body_texts *texts)
{
  size_t i;

  for (i = 0; i < texts->count; i++)
    mu_stream_unref (texts->item[i]);
}

static mu_stream_t
stream_slurp (mu_stream_t stream)
{
  mu_stream_t tmp;
  int rc = mu_memory_stream_create (&tmp, MU_STREAM_RDWR);
  if (rc)
    return NULL;
  rc = mu_stream_copy (tmp, stream, 0, NULL);
  if (rc)
    {
      mu_stream_destroy (&tmp);
      return NULL;
    }
  return tmp;
}

/* RFC 5173 5.2: a content-types list entry is either "type/subtype" (an
   exact match) or a bare "type" (matches any subtype); an empty string
   entry, or an empty list, matches any part. */
static int
content_type_matches (const char *type, const char *subtype,
		      char *content_type, mu_sieve_machine_t mach)
{
  char *slash;

  if (!content_type)
    return 1;
  slash = strchr (content_type, '/');
  if (slash)
    {
      size_t typelen;

      /*
       * RFC 5173, 5.2:
       * If an individual content type begins or ends with a '/' (slash) or
       * contains multiple slashes, then it matches no content types.
       */
      if (slash == content_type || slash[1] == 0 || strchr (slash + 1, '/'))
	return 1;

      typelen = slash - content_type;
      if (strlen (type) == typelen
	  && !mu_c_strncasecmp (type, content_type, typelen)
	  && !mu_c_strcasecmp (subtype, slash + 1))
	return 1;
    }
  else if (!mu_c_strcasecmp (type, content_type))
    return 1;

  return 0;
}

/* Read 'part's body, decoding a base64 or quoted-printable
   Content-Transfer-Encoding.  Other/absent encodings (7bit, 8bit,
   binary) need no decoding. */
static mu_stream_t
decode_part_body (mu_message_t part)
{
  mu_body_t body;
  mu_stream_t stream, ret;
  mu_header_t header;
  char *encoding = NULL;

  if (mu_message_get_body (part, &body)
      || mu_body_get_streamref (body, &stream))
    return NULL;

  if (mu_message_get_header (part, &header) == 0)
    mu_header_aget_value_unfold (header, MU_HEADER_CONTENT_TRANSFER_ENCODING,
				 &encoding);
  if (encoding)
    {
      mu_strlower (encoding);
      if (!strcmp (encoding, "base64")
	  || !strcmp (encoding, "quoted-printable"))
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

  ret = stream_slurp (stream);
  mu_stream_unref (stream);
  return ret;
}

struct collect_part_info
{
  mu_sieve_machine_t mach;
  enum body_mode mode;
  char *content_type;
  struct body_texts *texts;
};

static int
select_part (struct collect_part_info *info,
	     struct mu_mime_descend const *desc)
{
  char *type, *subtype;

  if (desc->content_type)
    {
      type = desc->content_type->type;
      subtype = desc->content_type->subtype;
    }
  else
    {
      type = "text";
      subtype = "plain";
    }
  if (info->mode == BODY_TEXT)
    return type && mu_c_strcasecmp (type, "text") == 0;
  else if (info->mode == BODY_CONTENT &&
	   strcmp (info->content_type, "message/rfc822") == 0)
    return desc->up && desc->up->content_type &&
      content_type_matches (desc->up->content_type->type,
			    desc->up->content_type->subtype,
			    info->content_type, info->mach);
  else
    return content_type_matches (type, subtype,
				 info->content_type, info->mach);
}

static int
collect_body_action (mu_message_t msg, struct mu_mime_descend const *desc,
		     void *data)
{
  struct collect_part_info *info = data;
  if (select_part (info, desc))
    {
      switch (info->mode)
	{
	case BODY_RAW:
	  {
	    mu_body_t body;
	    mu_stream_t stream, text;
	    if (mu_message_get_body (msg, &body)
		|| mu_body_get_streamref (body, &stream))
	      // FIXME: error message/return?
	      return 0;
	    text = stream_slurp (stream);
	    mu_stream_unref (stream);
	    body_texts_add (info->texts, text);
	  }
	  break;

	case BODY_TEXT:
	  body_texts_add (info->texts, decode_part_body (msg));
	  break;

	case BODY_CONTENT:
	  {
	    char *type =
	      desc->content_type ? desc->content_type->type : "text";
	    if (mu_c_strcasecmp (type, MU_MIME_CONTENT_TYPE_MULTIPART) == 0)
	      {
		/*
		 * If the :content specification matches a multipart
		 * MIME part, only the prologue and epilogue sections
		 * of the part will be searched for the key strings,
		 * treating the entire prologue and the entire epilogue
		 * as separate strings; the contents of nested parts
		 * are only searched if their respective types match
		 * the :content specification.
		 */
		mu_stream_t part, text;
		if (mu_message_get_mime_preamble (msg, &part) == 0)
		  {
		    text = stream_slurp (part);
		    body_texts_add (info->texts, text);
		    mu_stream_unref (part);
		  }
		if (mu_message_get_mime_postamble (msg, &part) == 0)
		  {
		    text = stream_slurp (part);
		    body_texts_add (info->texts, text);
		    mu_stream_unref (part);
		  }
	      }
	    else if (strcmp (info->content_type, "message/rfc822") == 0 &&
		     desc->up &&
		     desc->up->content_type &&
		     mu_c_strcasecmp (desc->up->content_type->type, "message") == 0 &&
		     mu_c_strcasecmp (desc->up->content_type->subtype, "rfc822") == 0)
	      {
		/*
		 * If the :content specification matches a
		 * message/rfc822 MIME part, only the header
		 * of the nested message will be searched for
		 * the key strings, treating the header as a
		 * single string; the contents of the nested
		 * message body parts are only searched if their
		 * content type matches the :content specification.
		 */
		mu_header_t hdr;
		mu_stream_t str;

		if (!mu_message_get_header (msg, &hdr) &&
		    !mu_header_get_streamref (hdr, &str))
		  {
		    mu_stream_t text = stream_slurp (str);
		    body_texts_add (info->texts, text);
		    mu_stream_unref (str);
		  }
	      }
	    else
	      body_texts_add (info->texts, decode_part_body (msg));
	  }
	}
    }
  return 0;
}

static int
collect_body_cond (mu_message_t message, struct mu_mime_descend const *desc,
		    void *data)
{
  struct collect_part_info *info = data;
  return info->mode == BODY_RAW;
}

static int
collect_body_parts (mu_message_t message, enum body_mode mode,
		    char *content_type, mu_sieve_machine_t mach,
		    struct body_texts *texts)
{
  struct collect_part_info info = {
    .mach = mach,
    .mode = mode,
    .content_type = content_type,
    .texts = texts
  };
  return mu_message_mime_descend (message,
				  collect_body_cond, collect_body_action, 
				  NULL, &info);
}

static int
retrieve_body_part (void *item, void *data, size_t idx, char **pval)
{
  struct body_texts *texts = data;
  mu_transport_t trans[2];
  int rc;

  if (idx >= texts->count)
    return MU_ERR_NOENT;
  rc = mu_stream_ioctl (texts->item[idx], MU_IOCTL_TRANSPORT, MU_IOCTL_OP_GET,
			&trans);
  if (rc == 0)
    {
      if ((*pval = strndup ((char*)trans[0], MU_SIEVE_BODY_TEST_MAX)) == NULL)
	rc = ENOMEM;
    }
  return rc;
}

static mu_sieve_tag_def_t body_transform_tags[] = {
  { "raw", SVT_VOID },
  { "content", SVT_STRING },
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
  char *content_type = NULL;
  enum body_mode mode = BODY_TEXT;
  struct body_texts texts;
  int rc;

  memset (&texts, 0, sizeof (texts));

  if (mu_sieve_get_tag (mach, "raw", SVT_VOID, NULL))
    mode = BODY_RAW;

  if (mu_sieve_get_tag (mach, "content", SVT_STRING, &content_type))
    mode = BODY_CONTENT;

  rc = collect_body_parts (mach->msg, mode, content_type, mach, &texts)
	 || mu_sieve_vlist_compare (mach, keys, keys, retrieve_body_part, NULL,
				    &texts);

  body_texts_free (&texts);

  return rc;
}
