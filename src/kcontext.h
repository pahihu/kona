#ifndef KCONTEXT_H
#define KCONTEXT_H
/* The ordinary console, timer and IPC share a serialized namespace.
 * Only actual each-parallel interpreter workers install an override. */
typedef struct KWorkerContext {
  K tree, gset, idx, anchors, args, who, port, client;
  S directory;
  struct BindingChunk *lazy;
  K builtins[256];
} KWorkerContext;
extern KONA_TLS KWorkerContext *workerContext;
extern I parallelAlloc;
extern K KTREE,KONA_GSET,KONA_IDX;
extern S d_;
static inline K *konaTreeSlot(void){return parallelAlloc&&workerContext?&workerContext->tree:&KTREE;}
static inline S *konaDirSlot(void){return parallelAlloc&&workerContext?&workerContext->directory:&d_;}
static inline K *konaGsetSlot(void){return parallelAlloc&&workerContext?&workerContext->gset:&KONA_GSET;}
static inline K *konaIdxSlot(void){return parallelAlloc&&workerContext?&workerContext->idx:&KONA_IDX;}
#define KTREE (*konaTreeSlot())
#define d_ (*konaDirSlot())
#define KONA_GSET (*konaGsetSlot())
#define KONA_IDX (*konaIdxSlot())
/* Only namespace-name resolution may borrow an unexposed directory.
 * Values handed to the evaluator must be complete ordinary K objects. */
void parallelBindingValue(K entry);
void parallelBindingExpose(K value);
/* Side-effect entry points must reject before touching process state. */
static inline I inThreadTask(void){return parallelAlloc&&workerContext!=0;}
#endif
