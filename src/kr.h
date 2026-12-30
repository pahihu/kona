#ifndef KONA_KR_H
#define KONA_KR_H
/* Persistent script records use only portable K data. Neither a word
 * pointer, a live dictionary entry nor a native closure is serialized. */
#define KR_MAX_BYTES (64U*1024U*1024U)
#define KR_MAX_ENTRY (1024U*1024U)
#define KR_MAX_RECORDS 100000
extern KONA_TLS I krParsing;
I krNoteName(S name,I create);
K krCompileEntry(S source);
I krValidateEntry(K record);
K krExecuteEntry(K record,S source);
I krLines(K records);
K krCompileFile(S source,S destination);
K krReadFile(S path);
I krSuffix(S path,S suffix);
#endif
