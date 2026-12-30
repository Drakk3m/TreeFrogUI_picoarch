#ifndef RA_V1_LIMITS_H
#define RA_V1_LIMITS_H

/* Pinned Achievement Data Contract v1, validation-rules.md.
 * Provider-specific syntax and memory policy are in ra_v1_nes.h. */
#define RA_V1_DOCUMENT_BYTES (192u * 1024u)
#define RA_V1_CONTENT_BYTES (256u * 1024u * 1024u)
#define RA_V1_ACHIEVEMENTS 128u
#define RA_V1_CONDITION_BYTES 1024u
#define RA_V1_PREP_BYTES (384u * 1024u)
#define RA_V1_WORKER_STACK_BYTES (128u * 1024u)
#define RA_V1_POPUP_QUEUE 6u

#endif
