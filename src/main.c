#include <stdio.h>
#include <string.h>
#include "kvstore.h"
#include <stdlib.h>
#include <signal.h>

// 判断SIGTIN是否出现
static volatile sig_atomic_t g_stop = 0;
// handler函数
static void on_sigint(int sig){
    (void)sig;
    g_stop = 1; 
}


// 接受命令行参数
int main(void) {

    // 拦截SIGINT
    signal(SIGINT,on_sigint);

    // 初始化
    Node *node = malloc(sizeof(Node));
    if(node == NULL) return 1;
    kv_init(node);

    // 定义自变量
    char line[256];
    char *cmd, *key, *value;

    while(g_stop == 0){

        // 加入抬头
        printf("miniredis> ");
        fflush(stdout);     // 让抬头立刻发出去

        if (fgets(line, sizeof line, stdin) == NULL) {
            // EOF(Ctrl+D) 或出错/被信号打断,big bug
            break;
        }

        // 去掉换行——用户按enter会导致行尾多一个/n,读取时要扔掉
        line[strcspn(line, "\n")] = '\0';

        cmd = strtok(line, " \t");          //strtok是按分隔符切割字符串
        if (cmd == NULL) continue;          // 空行 

        if (strcmp(cmd, "SET") == 0) {

            key = strtok(NULL, " \t");
            value = strtok(NULL, " \t");

            if (key != NULL && value != NULL) {

                kv_set(node, key, value);
                printf("Set successfully\n");
                continue;

            } else {

                printf("usage: SET <key> <value>\n");

            }
        }
        else if(strcmp(cmd,"GET") == 0){

            key = strtok(NULL," \t");

            if(key != NULL){

                const char *value = kv_get(node,key);

                printf("%s\n",value);
                continue;

            }else{

                printf("usage: GET <key>\n");

            }

        }else if(strcmp(cmd,"EXIT") == 0){
            printf("thinks for u use\n");
            break;
        }else{
            printf("usage: SET|GET|EXIT \n");
        }

        
    }

    kv_free(node);
    printf("bye\n");
    return 0;

}






