#ifndef KONA_REACTIVE_H
#define KONA_REACTIVE_H
extern I reactiveGlobalEnabled,reactiveRecordCount;
extern KONA_TLS I reactiveWorkerEnabled;
#define reactiveEnabled (*(workerContext?&reactiveWorkerEnabled:&reactiveGlobalEnabled))
I reactiveHasActive(void);
K reactiveInspect(S name,S currentDirectory);
I reactiveRead(K *slot);
void reactiveObserve(K *slot);
void reactiveForget(K entry);
void reactiveMaybeEnable(K value);
K reactiveEval(K source,S directory);
typedef struct ReactiveWrite {
  K *slot,entry,before;
  S name;
  I container;
  struct ReactiveWrite *prev;
} ReactiveWrite;
I reactiveBegin(ReactiveWrite *w,K *slot,I readOld,K rhs);
I reactiveEnd(ReactiveWrite *w,I success);
#endif
