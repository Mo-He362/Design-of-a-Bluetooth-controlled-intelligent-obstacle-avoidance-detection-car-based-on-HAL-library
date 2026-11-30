/* chapter-2.h
 * 新的程序入口：chapter-2.c 只包含 1.8 节的 chapter_main()，
 * 通过包含 chapter-1.h 来调用 chapter-1 中的全部函数与变量。
 */
#ifndef __CHAPTER_2_H
#define __CHAPTER_2_H

#ifdef __cplusplus
extern "C" {
#endif

#include "chapter-1.h"   /* 使 chapter-2 能调用 chapter-1 的所有函数/变量 */

void chapter_main(void);  /* 程序入口，由 main() 调用 */

#ifdef __cplusplus
}
#endif

#endif /* __CHAPTER_2_H */
