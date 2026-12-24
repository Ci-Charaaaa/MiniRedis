#include <stdio.h>
#include "kvstore.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

void kv_init(Node *head_node){
	
	head_node->is_head = true;

	head_node->value = NULL;

	head_node->next_node = NULL;
	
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

	Node *need_node = head_node;

	while(need_node->next_node !=NULL){

		if(strcmp(need_node->next_node->value->key,key) == 0)
			return need_node->next_node->value->value;

                need_node = need_node->next_node;
        
	};

	return "not exist";

}




