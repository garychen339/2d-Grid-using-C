#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "proj4.h"

/*
 * The task_t struct stores the starting position and direction
 * of one diagonal to process.
 * startRow and startCol are the first cell of the diagonal.
 * deltaCol is either 1 (down-right) or -1 (down-left).
 */
typedef struct {
    int startRow;
    int startCol;
    int deltaCol;
} task_t;

/*
 * The thread_data_t struct stores the data each thread needs.
 * input points to the original grid.
 * localOutput points to this thread's private output grid.
 * target is the required diagonal sum.
 * tasks is the full list of diagonal tasks.
 * taskCount is the total number of tasks.
 * threadId is this thread's id from 0 to threadCount - 1.
 * threadCount is the total number of threads being used.
 */
typedef struct {
    grid * input;
    grid * localOutput;
    unsigned long target;
    task_t * tasks;
    int taskCount;
    int threadId;
    int threadCount;
} thread_data_t;

/*
 * allocateGrid
 * Input: pointer to a grid and the size n.
 * Output: none.
 * Assumption: g is a valid pointer.
 * This function allocates an n-by-n grid on the heap and initializes
 * every entry to 0.
 */
static void allocateGrid(grid * g, unsigned int n) {
    unsigned int i;
    unsigned int j;

    g->n = n;
    g->p = (unsigned char **)malloc(n * sizeof(unsigned char *));
    if (g->p == NULL) {
        printf("Memory allocation failed.\n");
        exit(1);
    }

    for (i = 0; i < n; i++) {
        g->p[i] = (unsigned char *)malloc(n * sizeof(unsigned char));
        if (g->p[i] == NULL) {
            printf("Memory allocation failed.\n");
            exit(1);
        }
        for (j = 0; j < n; j++) {
            g->p[i][j] = 0;
        }
    }
}

/*
 * diagonalLength
 * Input: pointer to the input grid, starting row, starting column,
 * and the column direction deltaCol.
 * Output: the number of cells in that diagonal.
 * Assumption: deltaCol is either 1 or -1 and the start cell is valid.
 * This function computes the length of a diagonal that always moves
 * one row down and one column either right or left.
 */
static int diagonalLength(grid * input, int startRow, int startCol, int deltaCol) {
    int length;
    int row;
    int col;
    int n;

    length = 0;
    row = startRow;
    col = startCol;
    n = (int)input->n;

    while (row < n && col >= 0 && col < n) {
        length++;
        row++;
        col += deltaCol;
    }

    return length;
}

/*
 * markSegment
 * Input: pointer to the input grid, pointer to an output grid,
 * the starting row and column of a diagonal, the column direction,
 * and the left and right indices of a matching segment on that diagonal.
 * Output: none.
 * Assumption: left and right describe a valid segment on the diagonal.
 * This function copies the original digits from input into output for
 * every cell that belongs to one matching diagonal segment.
 */
static void markSegment(grid * input, grid * output,
                        int startRow, int startCol, int deltaCol,
                        int left, int right) {
    int index;

    for (index = left; index <= right; index++) {
        int row;
        int col;

        row = startRow + index;
        col = startCol + (index * deltaCol);
        output->p[row][col] = input->p[row][col];
    }
}

/*
 * processOneDiagonal
 * Input: pointer to the input grid, pointer to an output grid,
 * the target sum, and one diagonal task.
 * Output: none.
 * Assumption: the task describes one valid diagonal in the grid.
 * This function scans one diagonal using a sliding window. Since all
 * digits are between 1 and 9, the running sum can be adjusted in linear
 * time for that diagonal. Every contiguous segment whose sum equals
 * target is copied into the output grid.
 */
static void processOneDiagonal(grid * input, grid * output,
                               unsigned long target, task_t task) {
    int length;
    int left;
    int right;
    unsigned long sum;

    length = diagonalLength(input, task.startRow, task.startCol, task.deltaCol);
    left = 0;
    right = 0;
    sum = 0;

    while (right < length) {
        int rowRight;
        int colRight;

        rowRight = task.startRow + right;
        colRight = task.startCol + (right * task.deltaCol);
        sum += input->p[rowRight][colRight];

        while (left <= right && sum > target) {
            int rowLeft;
            int colLeft;

            rowLeft = task.startRow + left;
            colLeft = task.startCol + (left * task.deltaCol);
            sum -= input->p[rowLeft][colLeft];
            left++;
        }

        if (sum == target && left <= right) {
            markSegment(input, output,
                        task.startRow, task.startCol, task.deltaCol,
                        left, right);
        }

        right++;
    }
}

/*
 * worker
 * Input: one void pointer that is really a thread_data_t pointer.
 * Output: returns NULL.
 * Assumption: arg points to a valid thread_data_t struct.
 * This function processes roughly an equal share of the diagonal tasks
 * by assigning each thread every k-th task, where k is the number of threads.
 */
static void * worker(void * arg) {
    thread_data_t * data;
    int taskIndex;

    data = (thread_data_t *)arg;
    taskIndex = data->threadId;

    while (taskIndex < data->taskCount) {
        processOneDiagonal(data->input, data->localOutput,
                           data->target, data->tasks[taskIndex]);
        taskIndex += data->threadCount;
    }

    return NULL;
}

/*
 * buildTasks
 * Input: pointer to the input grid and a pointer to an int where
 * the task count will be stored.
 * Output: pointer to a dynamically allocated array of tasks.
 * Assumption: input and taskCount are valid pointers.
 * This function builds the full list of diagonals that must be processed:
 * all down-right diagonals and all down-left diagonals.
 */
static task_t * buildTasks(grid * input, int * taskCount) {
    int n;
    int totalTasks;
    int index;
    task_t * tasks;
    int col;
    int row;

    n = (int)input->n;
    totalTasks = (2 * n - 1) + (2 * n - 1);
    *taskCount = totalTasks;

    tasks = (task_t *)malloc(totalTasks * sizeof(task_t));
    if (tasks == NULL) {
        printf("Memory allocation failed.\n");
        exit(1);
    }

    index = 0;

    /* Down-right diagonals starting on the top row. */
    for (col = 0; col < n; col++) {
        tasks[index].startRow = 0;
        tasks[index].startCol = col;
        tasks[index].deltaCol = 1;
        index++;
    }

    /* Down-right diagonals starting on the left column, excluding (0,0). */
    for (row = 1; row < n; row++) {
        tasks[index].startRow = row;
        tasks[index].startCol = 0;
        tasks[index].deltaCol = 1;
        index++;
    }

    /* Down-left diagonals starting on the top row. */
    for (col = 0; col < n; col++) {
        tasks[index].startRow = 0;
        tasks[index].startCol = col;
        tasks[index].deltaCol = -1;
        index++;
    }

    /* Down-left diagonals starting on the right column, excluding (0,n-1). */
    for (row = 1; row < n; row++) {
        tasks[index].startRow = row;
        tasks[index].startCol = n - 1;
        tasks[index].deltaCol = -1;
        index++;
    }

    return tasks;
}

/*
 * mergeOutputs
 * Input: pointer to the final output grid, array of thread-local grids,
 * and the number of thread-local grids to merge.
 * Output: none.
 * Assumption: all grids are the same size.
 * This function combines thread-local outputs into the final output grid.
 * If any thread marked a cell, the original digit is copied into output.
 */
static void mergeOutputs(grid * output, grid localOutputs[], int count) {
    int gridIndex;
    unsigned int row;
    unsigned int col;

    for (gridIndex = 0; gridIndex < count; gridIndex++) {
        for (row = 0; row < output->n; row++) {
            for (col = 0; col < output->n; col++) {
                if (localOutputs[gridIndex].p[row][col] != 0) {
                    output->p[row][col] = localOutputs[gridIndex].p[row][col];
                }
            }
        }
    }
}

/*
 * initializeGrid
 * Input: pointer to a grid and the name of an input file.
 * Output: none.
 * Assumption: the input file is valid and contains an n-by-n grid of digits.
 * This function reads the input file, determines n from the first line,
 * allocates the grid, and stores the digits as unsigned chars.
 */
void initializeGrid(grid * g, char * fileName) {
    FILE * fp;
    char ch;
    unsigned int n;
    unsigned int i;
    unsigned int j;

    fp = fopen(fileName, "r");
    if (fp == NULL) {
        printf("Error opening file %s\n", fileName);
        exit(1);
    }

    n = 0;
    ch = (char)fgetc(fp);
    while (ch != '\n' && ch != EOF) {
        if (ch >= '1' && ch <= '9') {
            n++;
        }
        ch = (char)fgetc(fp);
    }

    allocateGrid(g, n);
    rewind(fp);

    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            ch = (char)fgetc(fp);
            while (ch == '\n' || ch == '\r' || ch == ' ' || ch == '\t') {
                ch = (char)fgetc(fp);
            }
            g->p[i][j] = (unsigned char)(ch - '0');
        }
    }

    fclose(fp);
}

/*
 * diagonalSums
 * Input: pointer to the input grid, the target sum s, pointer to
 * the output grid, and the number of threads t.
 * Output: none.
 * Assumption: 1 <= t <= 3 and all inputs are valid.
 * This function finds every diagonal segment whose sum equals s
 * in diagonal directions. When t is 1, the main thread does all work.
 * When t is 2 or 3, POSIX threads are created and each thread processes
 * roughly an equal share of the diagonals.
 */
void diagonalSums(grid * input, unsigned long s, grid * output, int t) {
    task_t * tasks;
    int taskCount;
    int threadIndex;
    pthread_t threads[3];
    thread_data_t threadData[3];
    grid localOutputs[3];

    allocateGrid(output, input->n);
    tasks = buildTasks(input, &taskCount);

    if (t == 1) {
        int taskIndex;

        for (taskIndex = 0; taskIndex < taskCount; taskIndex++) {
            processOneDiagonal(input, output, s, tasks[taskIndex]);
        }
    }
    else {
        for (threadIndex = 0; threadIndex < t; threadIndex++) {
            allocateGrid(&localOutputs[threadIndex], input->n);

            threadData[threadIndex].input = input;
            threadData[threadIndex].localOutput = &localOutputs[threadIndex];
            threadData[threadIndex].target = s;
            threadData[threadIndex].tasks = tasks;
            threadData[threadIndex].taskCount = taskCount;
            threadData[threadIndex].threadId = threadIndex;
            threadData[threadIndex].threadCount = t;

            pthread_create(&threads[threadIndex], NULL,
                           worker, &threadData[threadIndex]);
        }

        for (threadIndex = 0; threadIndex < t; threadIndex++) {
            pthread_join(threads[threadIndex], NULL);
        }

        mergeOutputs(output, localOutputs, t);

        for (threadIndex = 0; threadIndex < t; threadIndex++) {
            freeGrid(&localOutputs[threadIndex]);
        }
    }

    free(tasks);
}

/*
 * writeGrid
 * Input: pointer to a grid and the name of an output file.
 * Output: none.
 * Assumption: g is a valid grid.
 * This function creates or overwrites the output file and writes the grid
 * with no spaces, one row per line. If the file is created, owner read/write
 * permissions are requested.
 */
void writeGrid(grid * g, char * fileName) {
    int fd;
    FILE * fp;
    unsigned int i;
    unsigned int j;

    fd = open(fileName, O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
    if (fd < 0) {
        printf("Error opening output file %s\n", fileName);
        exit(1);
    }

    fp = fdopen(fd, "w");
    if (fp == NULL) {
        close(fd);
        printf("Error opening output file %s\n", fileName);
        exit(1);
    }

    for (i = 0; i < g->n; i++) {
        for (j = 0; j < g->n; j++) {
            fprintf(fp, "%d", g->p[i][j]);
        }
        fprintf(fp, "\n");
    }

    fclose(fp);
}

/*
 * freeGrid
 * Input: pointer to a grid.
 * Output: none.
 * Assumption: g is a valid pointer.
 * This function frees all heap memory used by the grid and resets its fields.
 */
void freeGrid(grid * g) {
    unsigned int i;

    if (g != NULL && g->p != NULL) {
        for (i = 0; i < g->n; i++) {
            free(g->p[i]);
        }
        free(g->p);
        g->p = NULL;
        g->n = 0;
    }
}
