#ifndef REGEX_H
#define REGEX_H

extern void re_reset(void);
extern char *re_comp(char *);
extern int re_exec(char *);
extern void re_modw(char *);
extern int re_subs(char *, char *);

#endif /* REGEX_H */
