#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define MAX_K 20 /* Верхняя граница доски, как в лекции Костюка {n<=20} */

typedef struct {
    unsigned long long calls;       /* Количество рекурсивных вызовов */
    unsigned long long inspections; /* Количество проверок ячеек / флагов */
} QueenStats;

typedef struct {
    int k;
    int printSolutions;
    unsigned long long count;
    int **board;       /* Матрица K x K: 1 - ферзь, 0 - пустая клетка */
    QueenStats *stats;
} MatrixState;

typedef struct {
    int k;
    int printSolutions;
    unsigned long long count;
    int *Q;            /* Q[j] = номер строки (1..K) для столбца j+1 */
    int *S;            /* Множество занятых строк: [0..K-1] */
    int *R;            /* Правые диагонали (j - i): сдвиг +(K-1) -> [0..2K-2] */
    int *L;            /* Левые диагонали  (j + i): индекс -> [0..2K-2] */
    QueenStats *stats;
} KostyukState;

typedef int (*QueenSolverFn)(int k, int printSolutions,
                             QueenStats *stats,
                             unsigned long long *outCount);

/* Очистка остатка строки в буфере stdin */
static void flushLine(void) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) {
    }
}

/* Безопасный ввод целого числа в диапазоне [minVal; maxVal] */
static int readIntInRange(const char *prompt, int minVal, int maxVal, int *outVal) {
    char buf[128];

    if (outVal == NULL) {
        return 0;
    }

    while (1) {
        printf("%s", prompt);
        fflush(stdout);
        if (fgets(buf, (int)sizeof(buf), stdin) == NULL) {
            return 0;
        }

        if (strchr(buf, '\n') == NULL && !feof(stdin)) {
            flushLine();
            printf("Ошибка: слишком длинная строка. Введите целое число от %d до %d.\n",
                   minVal, maxVal);
            continue;
        }

        const char *p = buf;
        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }

        if (*p == '\0') {
            printf("Ошибка: пустой ввод. Введите целое число от %d до %d.\n",
                   minVal, maxVal);
            continue;
        }

        if (minVal >= 0 && !isdigit((unsigned char)*p)) {
            printf("Ошибка: введите целое число без лишних знаков в диапазоне [%d; %d].\n",
                   minVal, maxVal);
            continue;
        }

        char *endptr = NULL;
        errno = 0;
        long val = strtol(p, &endptr, 10);

        if (endptr == p) {
            printf("Ошибка: введите целое число от %d до %d.\n", minVal, maxVal);
            continue;
        }

        while (*endptr != '\0' && isspace((unsigned char)*endptr)) {
            endptr++;
        }

        if (*endptr != '\0' || errno == ERANGE || val < minVal || val > maxVal) {
            printf("Ошибка: требуется целое число в диапазоне [%d; %d].\n",
                   minVal, maxVal);
            continue;
        }

        *outVal = (int)val;
        return 1;
    }
}

/* Освобождение первых rows строк матрицы и массива указателей */
static void freeMatrix(int **board, int rows) {
    if (board == NULL) {
        return;
    }
    for (int i = 0; i < rows; i++) {
        free(board[i]);
    }
    free(board);
}

/* Выделение нулевой матрицы k x k с откатом при ошибке памяти */
static int **allocateMatrix(int k) {
    int **board = calloc((size_t)k, sizeof(*board));
    if (board == NULL) {
        return NULL;
    }

    for (int i = 0; i < k; i++) {
        board[i] = calloc((size_t)k, sizeof(*board[i]));
        if (board[i] == NULL) {
            freeMatrix(board, i);
            return NULL;
        }
    }
    return board;
}

/*
 * Проверка безопасности клетки (row, col) по двумерной матрице.
 * Поскольку алгоритм ставит по одному ферзю в каждый столбец слева направо,
 * в столбце col и правее ферзей ещё нет — проверяем только строку и обе
 * диагонали слева от col.
 */
static int isSafeMatrix(int **board, int row, int col, int k, QueenStats *stats) {
    for (int c = 0; c < col; c++) {
        if (stats != NULL) {
            stats->inspections++;
        }
        if (board[row][c] == 1) {
            return 0;
        }
    }

    for (int r = row - 1, c = col - 1; r >= 0 && c >= 0; r--, c--) {
        if (stats != NULL) {
            stats->inspections++;
        }
        if (board[r][c] == 1) {
            return 0;
        }
    }

    for (int r = row + 1, c = col - 1; r < k && c >= 0; r++, c--) {
        if (stats != NULL) {
            stats->inspections++;
        }
        if (board[r][c] == 1) {
            return 0;
        }
    }

    return 1;
}

/* Печать расстановки из матрицы (без вспомогательного 1D-массива) */
static void printMatrixBoard(int **board, int k, unsigned long long num) {
    printf("Расстановка #%llu (строки по столбцам:", num);
    for (int c = 0; c < k; c++) {
        for (int r = 0; r < k; r++) {
            if (board[r][c] == 1) {
                printf(" %d", r + 1);
                break;
            }
        }
    }
    printf("):\n");

    for (int r = 0; r < k; r++) {
        for (int c = 0; c < k; c++) {
            printf(" %c", board[r][c] ? 'Q' : '.');
        }
        putchar('\n');
    }
    putchar('\n');
}

/* Рекурсивный перебор с возвратом на матрице K x K */
static void backtrackMatrix(MatrixState *state, int col) {
    if (state->stats != NULL) {
        state->stats->calls++;
    }

    for (int row = 0; row < state->k; row++) {
        if (isSafeMatrix(state->board, row, col, state->k, state->stats)) {
            state->board[row][col] = 1;

            if (col == state->k - 1) {
                state->count++;
                if (state->printSolutions) {
                    printMatrixBoard(state->board, state->k, state->count);
                }
            } else {
                backtrackMatrix(state, col + 1);
            }

            state->board[row][col] = 0;
        }
    }
}

/* Способ 1: решение в лоб с использованием двумерной матрицы K x K */
static int solveQueensMatrix(int k, int printSolutions, QueenStats *stats,
                             unsigned long long *outCount) {
    if (k < 1 || k > MAX_K || outCount == NULL) {
        return 0;
    }

    int **board = allocateMatrix(k);
    if (board == NULL) {
        return 0;
    }

    if (stats != NULL) {
        stats->calls = 0;
        stats->inspections = 0;
    }

    MatrixState state;
    state.k = k;
    state.printSolutions = printSolutions;
    state.count = 0;
    state.board = board;
    state.stats = stats;

    backtrackMatrix(&state, 0);

    *outCount = state.count;
    freeMatrix(board, k);
    return 1;
}

/*
 * Рекурсивный шаг алгоритма Костюка Ю.Л. (Лекция 6, процедура Queen(j)).
 * В C нет отрицательных индексов, поэтому:
 * - правые диагонали (j - i) в [-(K-1); K-1] сдвигаются на offset = K-1 -> [0; 2K-2];
 * - левые диагонали (j + i) в 0-индексации уже лежат в [0; 2K-2]
 *   (что эквивалентно вычитанию 2 из 1-индексированного диапазона [2; 2K]).
 */
static void backtrackKostyuk(KostyukState *state, int j) {
    int k = state->k;
    int offset = k - 1;

    if (state->stats != NULL) {
        state->stats->calls++;
    }

    for (int i = 0; i < k; i++) {
        int rIdx = j - i + offset;
        int lIdx = j + i;
        int safe = 1;

        /* Эквивалент (S[i]=0) and (R[j-i]=0) and (L[j+i]=0) с подсчётом проверок */
        if (state->stats != NULL) {
            state->stats->inspections++;
        }
        if (state->S[i] != 0) {
            safe = 0;
        } else {
            if (state->stats != NULL) {
                state->stats->inspections++;
            }
            if (state->R[rIdx] != 0) {
                safe = 0;
            } else {
                if (state->stats != NULL) {
                    state->stats->inspections++;
                }
                if (state->L[lIdx] != 0) {
                    safe = 0;
                }
            }
        }

        if (safe) {
            state->S[i] = 1;
            state->R[rIdx] = 1;
            state->L[lIdx] = 1;
            state->Q[j] = i + 1; /* Формат вывода 1..K (как в лекции) */

            if (j == k - 1) {
                state->count++;
                if (state->printSolutions) {
                    printf("#%llu:", state->count);
                    for (int m = 0; m < k; m++) {
                        printf("%3d", state->Q[m]);
                    }
                    putchar('\n');
                }
            } else {
                backtrackKostyuk(state, j + 1);
            }

            state->S[i] = 0;
            state->R[rIdx] = 0;
            state->L[lIdx] = 0;
        }
    }
}

/* Способ 2: алгоритм Костюка Ю.Л. (без матрицы, двоичные множества S, R, L) */
static int solveQueensKostyuk(int k, int printSolutions, QueenStats *stats,
                              unsigned long long *outCount) {
    if (k < 1 || k > MAX_K || outCount == NULL) {
        return 0;
    }

    size_t diagSize = (size_t)(2 * k - 1);
    int *Q = calloc((size_t)k, sizeof(*Q));
    int *S = calloc((size_t)k, sizeof(*S));
    int *R = calloc(diagSize, sizeof(*R));
    int *L = calloc(diagSize, sizeof(*L));

    if (Q == NULL || S == NULL || R == NULL || L == NULL) {
        free(Q);
        free(S);
        free(R);
        free(L);
        return 0;
    }

    if (stats != NULL) {
        stats->calls = 0;
        stats->inspections = 0;
    }

    KostyukState state;
    state.k = k;
    state.printSolutions = printSolutions;
    state.count = 0;
    state.Q = Q;
    state.S = S;
    state.R = R;
    state.L = L;
    state.stats = stats;

    backtrackKostyuk(&state, 0);

    *outCount = state.count;
    free(Q);
    free(S);
    free(R);
    free(L);
    return 1;
}

/* Подбор числа повторений для устойчивого замера времени */
static int chooseBenchmarkIterations(int k) {
    if (k <= 6) {
        return 5000;
    }
    if (k <= 8) {
        return 500;
    }
    if (k <= 10) {
        return 20;
    }
    if (k == 11) {
        return 3;
    }
    return 1;
}

/* Чистый замер среднего времени выполнения функции без вывода в консоль */
static int measureSolverMs(QueenSolverFn solver, int k, int iters,
                           unsigned long long expectedCount,
                           double *outMs) {
    if (solver == NULL || outMs == NULL || iters < 1) {
        return 0;
    }

    clock_t start = clock();
    if (start == (clock_t)-1) {
        *outMs = -1.0;
        return 1;
    }

    for (int iter = 0; iter < iters; iter++) {
        unsigned long long tmp = 0;
        if (!solver(k, 0, NULL, &tmp) || tmp != expectedCount) {
            return 0;
        }
    }

    clock_t end = clock();
    if (end == (clock_t)-1) {
        *outMs = -1.0;
        return 1;
    }

    *outMs = ((double)(end - start) * 1000.0) /
             ((double)CLOCKS_PER_SEC * (double)iters);
    return 1;
}

int main(void) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    int k = 0;
    int printSolutions = 1;

    printf("Задача о расстановке K ферзей на доске K x K\n");
    if (!readIntInRange("Введите K (от 1 до 20): ", 1, MAX_K, &k)) {
        fprintf(stderr, "Ввод прерван.\n");
        return 1;
    }

    if (k >= 14) {
        int proceed = 0;
        printf("Внимание: при K = %d полный перебор займёт значительное время.\n", k);
        if (!readIntInRange("Продолжить расчёт? (1 - да, 0 - выход): ",
                            0, 1, &proceed)) {
            fprintf(stderr, "Ввод прерван.\n");
            return 1;
        }
        if (!proceed) {
            printf("Расчёт отменён пользователем.\n");
            return 0;
        }
    }

    if (!readIntInRange("Выводить все расстановки? (1 - да, 0 - только итог и сравнение): ",
                        0, 1, &printSolutions)) {
        fprintf(stderr, "Ввод прерван.\n");
        return 1;
    }

    if (printSolutions && k >= 10) {
        int keepPrinting = 0;
        printf("Внимание: при K = %d решений много, вывод сильно загрузит консоль.\n", k);
        if (!readIntInRange("Точно выводить каждую расстановку? (1 - да, 0 - только итог): ",
                            0, 1, &keepPrinting)) {
            fprintf(stderr, "Ввод прерван.\n");
            return 1;
        }
        printSolutions = keepPrinting;
    }

    QueenStats statsMatrix = {0, 0};
    QueenStats statsKostyuk = {0, 0};
    unsigned long long countMatrix = 0;
    unsigned long long countKostyuk = 0;

    printf("\n=== Способ 1: с использованием матрицы %dx%d ===\n", k, k);
    if (!solveQueensMatrix(k, printSolutions, &statsMatrix, &countMatrix)) {
        fprintf(stderr, "Ошибка выделения памяти (матричный метод).\n");
        return 1;
    }
    if (countMatrix == 0) {
        printf("Решений нет.\n");
    }
    printf("Количество расстановок (матрица): %llu\n", countMatrix);

    printf("\n=== Способ 2: алгоритм Костюка Ю.Л. ===\n");
    if (!solveQueensKostyuk(k, printSolutions, &statsKostyuk, &countKostyuk)) {
        fprintf(stderr, "Ошибка выделения памяти (алгоритм Костюка).\n");
        return 1;
    }
    if (countKostyuk == 0) {
        printf("Решений нет.\n");
    }
    printf("Количество расстановок (Костюк): %llu\n", countKostyuk);

    if (countMatrix != countKostyuk) {
        fprintf(stderr, "Ошибка: результаты двух методов не совпали!\n");
        return 1;
    }

    printf("\n=== Сравнение алгоритмов (K = %d) ===\n", k);
    printf("Решений найдено:               %llu\n", countMatrix);
    printf("Рекурсивных вызовов (матрица): %llu\n", statsMatrix.calls);
    printf("Рекурсивных вызовов (Костюк):  %llu\n", statsKostyuk.calls);
    printf("Проверок ячеек (матрица):      %llu\n", statsMatrix.inspections);
    printf("Проверок флагов (Костюк):      %llu\n", statsKostyuk.inspections);

    if (k <= 12) {
        int iters = chooseBenchmarkIterations(k);
        double timeMatrixMs = -1.0;
        double timeKostyukMs = -1.0;

        if (!measureSolverMs(solveQueensMatrix, k, iters, countMatrix, &timeMatrixMs) ||
            !measureSolverMs(solveQueensKostyuk, k, iters, countKostyuk, &timeKostyukMs)) {
            fprintf(stderr, "Ошибка при замере времени.\n");
            return 1;
        }

        printf("Повторений для замера времени: %d\n", iters);
        if (timeMatrixMs >= 0.0 && timeKostyukMs >= 0.0) {
            printf("Среднее время (матрица):       %.4f мс\n", timeMatrixMs);
            printf("Среднее время (Костюк):        %.4f мс\n", timeKostyukMs);
        } else {
            printf("Не удалось измерить время с помощью clock().\n");
        }
    } else {
        printf("Замер времени: пропущен для K >= 13 во избежание долгого ожидания.\n");
    }

    return 0;
}