#ifdef HAVE_CONFIG_H
# include <config.h>
#endif
#include <string.h>
#include <mailutils/types.h>
#include <mailutils/message.h>
#include <mailutils/header.h>
#include <mailutils/stream.h>
#include <mailutils/errno.h>
#include <mailutils/util.h>
#include <mailutils/mime.h>
#include <mailutils/cstr.h>

static int
mu_mime_descend_free (struct mu_mime_descend *desc)
{
  mu_content_type_destroy (&desc->content_type);
}

static int
mu_mime_descend_init (struct mu_mime_descend *desc, size_t n, int reconstr,
		      mu_message_t msg,
		      char const *charset,
		      struct mu_mime_descend *up)
{
  int rc;
  mu_header_t hdr;
  char *s;
  
  memset (desc, 0, sizeof (*desc));
  desc->up = up;
  if (up)
    desc->depth = up->depth + 1;
  desc->part_no = n;
  desc->reconstr = reconstr;
  rc = mu_message_get_header (msg, &hdr);
  if (rc)
    return rc;
  rc = mu_header_aget_value_unfold (hdr, MU_HEADER_CONTENT_TYPE, &s);
  if (rc == MU_ERR_NOENT)
    desc->content_type = NULL;
  else if (rc)
    return rc;
  else if (*s == 0)
    {
      free (s);
      desc->content_type = NULL;
    }
  else
    {
      rc = mu_content_type_parse (s, charset, &desc->content_type);
      free (s);
      if (rc)
	return rc;
    }
  rc = mu_message_is_multipart (msg, &desc->ismime);
  if (rc)
    return rc;
  return mu_message_get_num_parts (msg, &desc->num_parts);
}

int
mu_mime_descend_coord (struct mu_mime_descend const *desc, mu_coord_t *retcrd)
{
  mu_coord_t crd;
  int i;
  struct mu_mime_descend *up;
  int rc;

  if (!desc || !retcrd)
    return MU_ERR_OUT_PTR_NULL;
  
  rc = mu_coord_alloc (&crd, desc->depth + 1);
  if (rc)
    return rc;
  for (i = desc->depth + 1; i > 0 && desc; i--, desc = desc->up)
    crd[i] = desc->part_no;
  if (desc || i)
    {
      free (crd);
      return EINVAL;
    }
  *retcrd = crd;
  return 0;
}

static int
process_part (mu_message_t part,
	      struct mu_mime_descend *desc,
	      size_t i,
	      int reconstr,
	      mu_mime_descend_fn cond,
	      mu_mime_descend_fn act,
	      char const *charset,
	      void *data);

static int
do_mime_descend (mu_message_t msg,
		 struct mu_mime_descend *desc,
		 mu_mime_descend_fn cond,
		 mu_mime_descend_fn act,
		 char const *charset,
		 void *data)
{
  int rc = 0;

  if (act)
    {
      rc = act (msg, desc, data);
      if (rc)
	return rc;
    }

  if (desc->ismime)
    {
      size_t i;
      struct mu_mime_descend sub;
      
      if (cond && cond (msg, desc, data))
	return 0;

      for (i = 1; i <= desc->num_parts; i++)
	{
	  mu_message_t part = NULL;
	  
	  rc = mu_message_get_part (msg, i, &part);
	  if (rc == 0)
	    rc = process_part (part, desc, i, 0, cond, act, charset, data);
	}
    }
  else if (desc->content_type &&
	   mu_c_strcasecmp (desc->content_type->type, "message") == 0 &&
	   mu_c_strcasecmp (desc->content_type->subtype, "rfc822") == 0)
    {
      mu_message_t part = NULL;

      if (cond && cond (msg, desc, data))
	return 0;

      rc = mu_message_unencapsulate (msg, &part, NULL);
      if (rc == 0)
	rc = process_part (part, desc, 0, 1, cond, act, charset, data);
    }
  return rc;
}

static int
process_part (mu_message_t part,
	      struct mu_mime_descend *desc,
	      size_t i,
	      int rec,
	      mu_mime_descend_fn cond,
	      mu_mime_descend_fn act,
	      char const *charset,
	      void *data)
{
  int rc;
  struct mu_mime_descend sub;
  
  mu_mime_descend_init (&sub, i, rec, part, charset, desc);
  rc = do_mime_descend (part, &sub, cond, act, charset, data);
  mu_mime_descend_free (&sub);
  return rc;
}

int
mu_message_mime_descend (mu_message_t msg, mu_mime_descend_fn cond,
			 mu_mime_descend_fn act,
			 char const *charset,
			 void *data)
{
  int rc;
  struct mu_mime_descend desc;
  
  mu_mime_descend_init (&desc, 1, 0, msg, charset, NULL);
  rc = do_mime_descend (msg, &desc, cond, act, charset, data);
  mu_mime_descend_free (&desc);
  return rc;
}

  
  
  

  


