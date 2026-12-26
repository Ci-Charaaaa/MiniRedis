#include <stdio.h>
#include "kvstore.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>		// errno和EINTR等错误状态
#include <fcntl.h>  	// open和相关的模式符/状态符
#include <unistd.h>  	// wirte
#include <stdint.h> 	// uint32_t
#include <stddef.h>		// size_t

void kv_init(Node *head_node){
	
	head_node->is_head = true;

	head_node->value = NULL;

	head_node->next_node = NULL;

    printf("无数据或读取数据错误,已初始化数据库\n");
	
};

void kv_free(Node *head_node) {
    
    if (head_node == NULL) {
        return;
    }

    kv_free(head_node->next_node);

    if (head_node->value != NULL) {
        free(head_node->value->key);
		free(head_node->value->value);
        free(head_node->value);
    }

    free(head_node);
}

// size_t 是无符号整数 (int) ,且可以按照环境自动转换 32 位/ 64 位等
static int write_all(int fd, const void *buf, size_t len) {

    const char *p = buf;
    while (len > 0) {
        ssize_t n = write(fd, p, len);
        if (n < 0) {
			// EINTR是系统调用导致的中断'错误',重新尝试即可
            if (errno == EINTR) continue;
            return -1;
        }
		// 正常无 0 ,为保证健壮性,防止意外出现 0 不会死循环
        if (n == 0) return -1;
        p += n;
        len -= n;
    }
    return 0;
}

int kv_save(const Node *head_node, const char *filename) {

    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;

    uint32_t magic = KV_MAGIC;
    uint32_t count = 0;

    // 数记录
    for (const Node *p = head_node->next_node; p != NULL; p = p->next_node) {
        count++;
    }

    // 写文件头
    if (write_all(fd, &magic, sizeof magic) < 0) goto fail;
    if (write_all(fd, &count, sizeof count) < 0) goto fail;

    // 写每条记录
    for (const Node *p = head_node->next_node; p != NULL; p = p->next_node) {
        // 计算 key_len 和 value_len 的长度
		uint32_t key_len,value_len;
		key_len   = (uint32_t)strlen(p->value->key);
    	value_len = (uint32_t)strlen(p->value->value);

        // 写 key_len、value_len
		if(write_all(fd, &key_len, sizeof key_len) < 0) goto fail;
		if(write_all(fd, &value_len, sizeof value_len) < 0) goto fail;

        // 写 key 内容、value 内容
		if(write_all(fd, p->value->key, key_len) < 0) goto fail;
		if(write_all(fd, p->value->value, value_len) < 0) goto fail;
        
    }

    if (close(fd) < 0) return -1;
    return 0;

fail:
    close(fd);
    return -1;
}

int kv_load(Node *node, const char *filename){

        int fd = open(filename, O_RDONLY);
        if (fd < 0) return -1;

        
        uint32_t magic = 0;
        uint32_t count = 0;

        // 没有正确读到字节或读的内容不对时，关闭
        if (read(fd, &magic, sizeof(magic)) <= 0 || magic != KV_MAGIC) {
            close(fd);
            return -1;
        }

        if (read(fd, &count, sizeof(count)) != (ssize_t)sizeof(count)) {
            close(fd);
            return -1;
        }
        if (count > 1000000) {
            close(fd);
            return -1;
        }

        node->is_head = true;
        node->value = NULL;
        node->next_node = NULL;

        for(uint32_t i = count; i > 0; i--){

            uint32_t key_len = 0;
            uint32_t value_len = 0;

            // 读两个长度,并比较读到的字节数(返回值)和实际字节数
            if (read(fd, &key_len, sizeof(key_len)) != (ssize_t)sizeof(key_len)) {
                close(fd);
                return -1;
            }
            if (read(fd, &value_len, sizeof(value_len)) != (ssize_t)sizeof(value_len)) {
                close(fd);
                return -1;
            }
            if (key_len > 1024 * 1024 || value_len > 1024 * 1024) {         // 过大
                close(fd);
                return -1;
            }
            
            // +1给\0留空
            char *key = malloc(key_len + 1);
            if (!key) { close(fd); return -1; }

            char *value = malloc(value_len + 1);
            if (!value) { free(key); close(fd); return -1; }

            if (read(fd, key, key_len) != (ssize_t)key_len) {
                free(key);
                free(value); 
                close(fd); 
                return -1;
            }
            key[key_len] = '\0';

            if (read(fd, value, value_len) != (ssize_t)value_len) {
                free(key); 
                free(value); 
                close(fd); 
                return -1;
            }
            value[value_len] = '\0';

            // 分配内存,防止函数结束自动销毁
            Node *next_node = malloc(sizeof(Node));
            if (!next_node) {
                free(key); 
                free(value); 
                close(fd); 
                return -1;
            }
            next_node->value = malloc(sizeof(Entry));
            if (!next_node->value) {
                free(next_node); 
                free(key); 
                free(value); 
                close(fd); 
                return -1;
            }
            
            //赋值与移动指针
            next_node->value->key = key;
            next_node->value->value = value;
            next_node->next_node = NULL;
            node->next_node = next_node;
            node = next_node;
        }

        printf("数据加载完毕,一共加载了 %u 条记录\n", count);
        close(fd);
        return 1;
}


int kv_set(Node *head_node,const char *key,const char *value){
	
	Node *last_node = head_node;

	Entry *new_entry = malloc(sizeof(Entry));
	new_entry->key = strdup(key);
	new_entry->value = strdup(value);

	Node *new_node = malloc(sizeof(Node));
	new_node->value = new_entry;
	new_node->next_node = NULL;

	while(last_node->next_node !=NULL){
	
		if(strcmp(last_node->next_node->value->key,key) == 0){
		
			free(last_node->next_node->value->value);
			last_node->next_node->value->value = strdup(value);

  	  		free(new_entry->key);   
    		free(new_entry->value);
    		free(new_entry);
    		free(new_node);

			return 1;
		}
		
		last_node = last_node->next_node;
	
	}last_node->next_node = new_node;

	return 1;
};

const char *kv_get(const Node *head_node,const char *key){

	const Node *need_node = head_node;

	while(need_node->next_node !=NULL){

		if(strcmp(need_node->next_node->value->key,key) == 0){
            return need_node->next_node->value->value;
        }

        need_node = need_node->next_node;
        
	};
    
    return "not exist";

}

void kv_dele(Node *head_node, char *key){

    Node *need_node = head_node;

	while(need_node->next_node !=NULL){

		if(strcmp(need_node->next_node->value->key,key) == 0) goto successed;

        need_node = need_node->next_node;
        
	};

    printf("not exist\n");
    
    successed:

    Node *dele_node = need_node->next_node;

    need_node->next_node = need_node->next_node->next_node;
    dele_node->next_node = NULL;

    kv_free(dele_node);

    printf("delete over\n");

}




