/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *                  The shell acts as a task running in user mode.
 *       The main function is to make system calls through the user's output.
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
 * persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * */

#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

#define SHELL_BEGIN 20
#define BUFFER_MAX_SIZE 100
#define ARG_MAX_NUM 20
#define ARG_MAX_LEN 20

char buf[BUFFER_MAX_SIZE];
char argv[ARG_MAX_NUM][ARG_MAX_LEN];

int parse(char* buf) {
    int argc = 0;
    for (int i = 0; i < ARG_MAX_NUM; i ++) {
        argv[i][0] = '\0';
    }

    while(1) {
        // check
        while(isspace(*buf)) {
            buf++;
        }
        if (*buf == '\0' || argc >= ARG_MAX_NUM) {
            break;
        }

        // fill        
        int j = 0;
        while (*buf != '\0' && j < ARG_MAX_LEN - 1 && !isspace(*buf)) {
            argv[argc][j] = *buf;
            buf++;
            j++;
        }
        while (*buf != '\0' && !isspace(*buf)) {
            buf++;
        }
        argv[argc][j] = '\0';
        argc++;
    }

    return argc;
}

int main(void)
{
    int ch;
    int argc;
    int pos    = 0;
    int stage2_key = 0; // 输入完了进入函数的第二部分
    buf[0] = '\0';
    sys_move_cursor(0, SHELL_BEGIN);
    printf("------------------- COMMAND -------------------\n");
    printf("> root@UCAS_OS: ");

    while (1)
    {
        // TODO [P3-task1]: call syscall to read UART port
        stage2_key = 0;
        while ((ch = sys_getchar()) == 255 || ch == -1);

        // TODO [P3-task1]: parse input
        // note: backspace maybe 8('\b') or 127(delete)

        if (ch == '\b' || ch == 127) {
            if(pos > 0) {
                printf("\b \b");
                sys_reflush();
                buf[--pos] = '\0';
            }

        } 
        // 换行 || enter
        else if (ch == '\n' || ch == '\r') {
            printf("\n");
            sys_reflush();
            buf[pos] = '\0';
            stage2_key = 1;
        } 
        else {
            if (pos < BUFFER_MAX_SIZE - 1) {
                printf("%c", (char)ch);
                sys_reflush();
                buf[pos++] = (char)ch;
            }
        }

        if (!stage2_key) {
            continue;
        }

        argc = parse(buf);
        if (argc == 0) {
            printf("> root@UCAS_OS: ");
            pos = 0;
            buf[0] = '\0';
            continue;
        }

        // TODO [P3-task1]: ps, exec, kill, clear    
        if (strcmp("ps", argv[0]) == 0 && argc == 1) {
            sys_ps();
        }

        else if (strcmp("exec", argv[0]) == 0) {
            if (argc < 2) {
                printf("Error: usage: exec <task> [args ...] [&]\n");
                printf("> root@UCAS_OS: ");
                pos = 0;
                buf[0] = '\0';
                continue;
            }
            int back = (strcmp("&",argv[argc-1]) == 0);
            int exec_argc = argc - back - 1;
            char* exec_argv[ARG_MAX_NUM];
            for (int i = 0; i < exec_argc; i++) {
                exec_argv[i] = argv[i+1];
            }

            pid_t pid = sys_exec(argv[1], exec_argc, exec_argv);

            if(pid!=0){
                printf("\n Info: execute %s successfully,pid = %d \n ",argv[1],pid);
                if(!back) sys_waitpid(pid);
            }
            else {
                printf("\nError: execute failed!!! \n ");
            }
        } 

        else if (strcmp("kill", argv[0])==0) {
            if (argc != 2) {
                printf("Error: usage: kill <pid>\n");
                printf("> root@UCAS_OS: ");
                pos = 0;
                buf[0] = '\0';
                continue;
            }
            pid_t pid = atoi(argv[1]);
            if(sys_kill(pid)==1){
                printf("Info: kill successfully,pid = %d \n ",pid);
            }
            else {
                printf("Error: can't find the process of pid %d \n ",pid);
            } 
        }
        else if (strcmp("clear",argv[0])==0) {
            sys_clear();
            sys_move_cursor(0,SHELL_BEGIN);
            printf("========================== COMMAND =========================\n ");
        }
        else if (strcmp("taskset",argv[0])==0) {
            if (argc >= 2 && strcmp("-p", argv[1]) == 0) {
                if (argc != 4) {
                    printf("Error: usage: taskset -p <mask> <pid>\n");
                    printf("> root@UCAS_OS: ");
                    pos = 0;
                    buf[0] = '\0';
                    continue;
                }

                int mask = atoi(argv[2]);
                pid_t pid = atoi(argv[3]);
                if (sys_taskset(pid, mask) == 0) {
                    printf("Info: set pid %d affinity mask = 0x%x successfully\n", pid, mask);
                }
                else {
                    printf("Error: taskset failed,pid = %d,mask = 0x%x\n", pid, mask);
                }
            }
            else {
                if (argc < 3) {
                    printf("Error: usage: taskset <mask> <task> [args ...] [&]\n");
                    printf("> root@UCAS_OS: ");
                    pos = 0;
                    buf[0] = '\0';
                    continue;
                }

                int mask = atoi(argv[1]);
                int back = (strcmp("&", argv[argc - 1]) == 0);
                int exec_argc = argc - back - 2;
                char* exec_argv[ARG_MAX_NUM];
                for (int i = 0; i < exec_argc; i++) {
                    exec_argv[i] = argv[i + 2];
                }

                pid_t pid = sys_exec(argv[2], exec_argc, exec_argv);
                if (pid != 0) {
                    if (sys_taskset(pid, mask) == 0) {
                        printf("\n Info: execute %s successfully,pid = %d,mask = 0x%x \n ",
                               argv[2], pid, mask);
                    }
                    else {
                        printf("\n Error: execute %s successfully,pid = %d,but taskset failed \n ",
                               argv[2], pid);
                    }
                    if (!back) sys_waitpid(pid);
                }
                else {
                    printf("\nError: execute failed!!! \n ");
                }
            }
        }
        else {
            printf("\n Error: Unknown command %s \n ",argv[0]);            
        }

        printf("> root@UCAS_OS: ");
        pos = 0;
        buf[0] = '\0';
        /************************************************************/
        /* Do not touch this comment. Reserved for future projects. */
        /************************************************************/    
    }

    return 0;
}
