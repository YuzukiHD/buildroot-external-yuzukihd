/*
* Copyright (c) 2019-2025 Allwinner Technology Co., Ltd. ALL rights reserved.
*
* Allwinner is a trademark of Allwinner Technology Co.,Ltd., registered in
* the the people's Republic of China and other countries.
* All Allwinner Technology Co.,Ltd. trademarks are used with permission.
*
* DISCLAIMER
* THIRD PARTY LICENCES MAY BE REQUIRED TO IMPLEMENT THE SOLUTION/PRODUCT.
* IF YOU NEED TO INTEGRATE THIRD PARTY’S TECHNOLOGY (SONY, DTS, DOLBY, AVS OR MPEGLA, ETC.)
* IN ALLWINNERS’SDK OR PRODUCTS, YOU SHALL BE SOLELY RESPONSIBLE TO OBTAIN
* ALL APPROPRIATELY REQUIRED THIRD PARTY LICENCES.
* ALLWINNER SHALL HAVE NO WARRANTY, INDEMNITY OR OTHER OBLIGATIONS WITH RESPECT TO MATTERS
* COVERED UNDER ANY REQUIRED THIRD PARTY LICENSE.
* YOU ARE SOLELY RESPONSIBLE FOR YOUR USAGE OF THIRD PARTY’S TECHNOLOGY.
*
*
* THIS SOFTWARE IS PROVIDED BY ALLWINNER"AS IS" AND TO THE MAXIMUM EXTENT
* PERMITTED BY LAW, ALLWINNER EXPRESSLY DISCLAIMS ALL WARRANTIES OF ANY KIND,
* WHETHER EXPRESS, IMPLIED OR STATUTORY, INCLUDING WITHOUT LIMITATION REGARDING
* THE TITLE, NON-INFRINGEMENT, ACCURACY, CONDITION, COMPLETENESS, PERFORMANCE
* OR MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
* IN NO EVENT SHALL ALLWINNER BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
* SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
* NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
* LOSS OF USE, DATA, OR PROFITS, OR BUSINESS INTERRUPTION)
* HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
* STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
* ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
* OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */


#ifndef ENCODER_LIST_H
#define ENCODER_LIST_H

static inline void EncoderPrefetchIon(const void *x)
{
    (void)x;
}

struct EncoderListNodeS
{
    struct EncoderListNodeS *next;
    struct EncoderListNodeS *prev;
};

struct EncoderListS
{
    struct EncoderListNodeS *head;
    struct EncoderListNodeS *tail;
};

#define EncoderListInit(list) do { \
    (list)->head = (list)->tail = (struct EncoderListNodeS *)(list);\
    }while (0)

#define EncoderListNodeInit(node) do { \
    (node)->next = (node)->prev = (node);\
    }while (0)

typedef struct EncoderListNodeS EncoderListNodeT;
typedef struct EncoderListS EncoderListT;

#define EncoderOffsetof(TYPE, MEMBER) ((size_t) &((TYPE *)0)->MEMBER)

#define EncoderContainerOf(ptr, type, member) ({ \
    const typeof(((type *)0)->member) *__mptr = (ptr); \
    (type *)((char *)__mptr - EncoderOffsetof(type,member) ); })


#define EncoderListEntry(ptr, type, member) \
    EncoderContainerOf(ptr, type, member)

#define EncoderListFirstEntry(ptr, type, member) \
    EncoderListEntry((ptr)->head, type, member)

#define EncoderListForEach(pos, list) \
    for (pos = (list)->head; \
            pos != (struct EncoderListNodeS *)(list);\
            pos = pos->next)

#define EncoderListForEachPrev(pos, list) \
    for (pos = (list)->tail; \
        pos != (struct EncoderListNodeS *)(list); \
        pos = pos->prev)

#define EncoderListForEachSafe(pos, n, list) \
    for (pos = (list)->head, n = pos->next; \
        pos != (struct EncoderListNodeS *)(list); \
        pos = n, n = pos->next)

#define EncoderListForEachSafeIon(pos, n, list) \
        for (pos = (list)->next, n = pos->next; pos != (list); \
        pos = n, n = pos->next)

#define EncoderListForEachPrevSafe(pos, n, list) \
    for (pos = (list)->tail, n = pos->prev; \
         pos != (struct EncoderListNodeS *)(list); \
         pos = n, n = pos->prev)

#define EncoderListForEachEntry(pos, list, member)                \
    for (pos = EncoderListEntry((list)->head, typeof(*pos), member);    \
         &pos->member != (struct EncoderListNodeS *)(list);     \
         pos = EncoderListEntry(pos->member.next, typeof(*pos), member))

#define EncoderListForEachEntryIon(pos, list, member) \
for (pos = EncoderListEntry((list)->next, typeof(*pos), member); \
     EncoderPrefetchIon(pos->member.next), &pos->member != (list);  \
     pos = EncoderListEntry(pos->member.next, typeof(*pos), member))

#define EncoderListForEachEntryReverse(pos, list, member)            \
    for (pos = EncoderListEntry((list)->tail, typeof(*pos), member);    \
         &pos->member != (struct EncoderListNodeS *)(list);     \
         pos = EncoderListEntry(pos->member.prev, typeof(*pos), member))

#define EncoderListForEachEntrySafe(pos, n, list, member)            \
    for (pos = EncoderListEntry((list)->head, typeof(*pos), member),    \
        n = EncoderListEntry(pos->member.next, typeof(*pos), member);    \
         &pos->member != (struct EncoderListNodeS *)(list);                     \
         pos = n, n = EncoderListEntry(n->member.next, typeof(*n), member))

#define EncoderListForEachEntrySafeReverse(pos, n, list, member)        \
    for (pos = EncoderListEntry((list)->prev, typeof(*pos), member),    \
        n = EncoderListEntry(pos->member.prev, typeof(*pos), member);    \
         &pos->member != (struct EncoderListNodeS *)(list);                     \
         pos = n, n = EncoderListEntry(n->member.prev, typeof(*n), member))

#define ENCODER_LIST_POISON1  ((void *) 0x00700700)
#define ENCODER_LIST_POISON2  ((void *) 0x00900900)

static inline void __EncoderListAdd(struct EncoderListNodeS *newList,
                        struct EncoderListNodeS *prev, struct EncoderListNodeS *next)
{
    next->prev = newList;
    newList->next = next;
    newList->prev = prev;
    prev->next = newList;
}

static inline void EncoderListAdd(struct EncoderListNodeS *newList, struct EncoderListS *list)
{
    __EncoderListAdd(newList, (struct EncoderListNodeS *)list, list->head);
}

static inline void EncoderListAddBefore(struct EncoderListNodeS *newList,
                                    struct EncoderListNodeS *pos)
{
    __EncoderListAdd(newList, pos->prev, pos);
}

static inline void EncoderListAddAfter(struct EncoderListNodeS *newList,
                                    struct EncoderListNodeS *pos)
{
    __EncoderListAdd(newList, pos, pos->next);
}

static inline void EncoderListAddTail(struct EncoderListNodeS *newList, struct EncoderListS *list)
{
    __EncoderListAdd(newList, list->tail, (struct EncoderListNodeS *)list);
}

static inline void __EncoderListDel(struct EncoderListNodeS *prev, struct EncoderListNodeS *next)
{
    next->prev = prev;
    prev->next = next;
}

static inline void EncoderListDel(struct EncoderListNodeS *node)
{
    __EncoderListDel(node->prev, node->next);
    node->next = ENCODER_LIST_POISON1;
    node->prev = ENCODER_LIST_POISON2;
}

static inline int EncoderListEmpty(const struct EncoderListS *list)
{
    return (list->head == (struct EncoderListNodeS *)list)
           && (list->tail == (struct EncoderListNodeS *)list);
}

#endif

#ifdef __cplusplus
    }
#endif

