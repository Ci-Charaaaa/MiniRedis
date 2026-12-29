#include "protocol.h"
#include "persistence.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>



int protocol_handle_line(Node *head_node, const char *line,char *reply, size_t reply_size){
    
    char *cmd = NULL;
    char *key = NULL;
    char *value = NULL;
    int p_son_id;

    // 复制一份line,因为strtok会修改字符串
    // strdup会拷贝字符串并分配一块新内存
    char *line_copy = strdup(line);
    if (line_copy == NULL) return -1;

    // 按空格和tab分块
    cmd = strtok(line_copy, " \t");
    if (cmd == NULL) {
        free(line_copy);
        return -1;
    }

    // 处理命令，strcmp对比两个字符串的内容是否相等
    if (strcmp(cmd, "SET") == 0) {
        key = strtok(NULL, " \t");
        value = strtok(NULL, " \t");

        if (key != NULL && value != NULL) {
            kv_set(head_node, key, value);
            // 格式化写入缓冲区,参数分别是缓冲区指针,写入字节数,写入内容
            snprintf(reply, reply_size, "+OK\n");
            free(line_copy);
            return 1;
        } else {
            snprintf(reply, reply_size, "usage: SET <key> <value>\n");
            free(line_copy);
            return 1;
        }
    }else if (strcmp(cmd, "GET") == 0) {
        key = strtok(NULL, " \t");

        if (key != NULL) {
            const char *value = kv_get(head_node, key);
            if (value != NULL) {
                snprintf(reply, reply_size, "$%s\n", value);
            } else {
                snprintf(reply, reply_size, "not exist\n");
            }
            free(line_copy);
            return 1;
        } else {
            snprintf(reply, reply_size, "usage: GET <key>\n");
            free(line_copy);
            return 1;
        }
    }else if(strcmp(cmd,"DEL") == 0){
        key = strtok(NULL, " \t");

        if (key != NULL) {
            kv_dele(head_node, key);
            snprintf(reply, reply_size, "+OK\n");
            free(line_copy);
            return 1;
        } else {
            snprintf(reply, reply_size, "usage: <key>\n");
            free(line_copy);
            return 1;
        }
    }else if (strcmp(cmd, "SAVE") == 0) {

            p_son_id = fork();

            if (p_son_id > 0) {
                snprintf(reply, reply_size, "Saving started...\n");
                free(line_copy);
                return 1;

            } else if (p_son_id == 0) {

                // 测试代码
                // unsigned int seconds = 10;
                // printf("sleep for 10s\n");
                // sleep(seconds);

                if (kv_save(head_node, "data/dump.rdb.tmp") == 0) {
                    goto successed;
                } else {
                    goto fail;
                }
            } else {
                    perror("fork");
                    snprintf(reply, reply_size, "save failed, please retry\n");
            }
    }else {
        snprintf(reply, reply_size, "-ERR unknown command '%s'\nusage: SET|GET|EXIT|DEL\n", cmd);
        free(line_copy);
        return 1;
    }

successed:
    if(p_son_id == 0 ){
        printf("the child process has finished successfully\n");

        // 测试代码
        // unsigned int seconds = 10;
        // printf("sleep for 10s\n");
        // sleep(seconds);
        // printf("wake up\n");

        rename("data/dump.rdb.tmp","data/dump.rdb");
        _exit(0);
    }
fail:
    if(p_son_id == 0 ){
        printf("the child process has failed \n");
        unlink("data/dump.rdb.tmp");
        _exit(0);
    }

    // 利用while可以在存在多个子进程时循环处理,直到没有子进程返回-1,自动退出
    while (waitpid(-1, NULL, 0) > 0) { }
    return 1;

}