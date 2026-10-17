/* Minimal macros for the host tests (Spec S2, R7). */

#ifndef PRUEBA_H
#define PRUEBA_H

#include <stdio.h>

extern int prueba_fallas;
extern int prueba_checks;

#define CHECK(c)                                                              \
    do {                                                                      \
        prueba_checks++;                                                      \
        if (!(c)) {                                                           \
            prueba_fallas++;                                                  \
            printf("%s:%d: falla: %s\n", __FILE__, __LINE__, #c);             \
        }                                                                     \
    } while (0)

#define CHECK_EQ(a, b)                                                        \
    do {                                                                      \
        unsigned long long a_ = (unsigned long long)(a);                      \
        unsigned long long b_ = (unsigned long long)(b);                      \
        prueba_checks++;                                                      \
        if (a_ != b_) {                                                       \
            prueba_fallas++;                                                  \
            printf("%s:%d: %s = %llu (0x%llx), se esperaba %llu (0x%llx)\n",  \
                   __FILE__, __LINE__, #a, a_, a_, b_, b_);                   \
        }                                                                     \
    } while (0)

/* Runs a test and reports its name if any check failed. */
#define PRUEBA(f)                                                             \
    do {                                                                      \
        int antes_ = prueba_fallas;                                           \
        f();                                                                  \
        printf("%-48s %s\n", #f, prueba_fallas == antes_ ? "ok" : "FALLA");   \
    } while (0)

#define PRUEBA_FIN()                                                          \
    (printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas),  \
     prueba_fallas != 0)

#endif /* PRUEBA_H */
