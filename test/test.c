#include <stdio.h>
#include "kvstore.h"
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>


int main(void) {

	Node *node = malloc(sizeof(Node));

	kv_init(node);
	kv_set(node, "name", "chara");
	kv_set(node, "lang", "C");

	
	const char *v = kv_get(node, "name");
	printf("get name = %s\n", v ? v : "(NULL)");

	
	v = kv_get(node, "nope");
	printf("get nope = %s\n", v ? v : "(NULL)");

	kv_free(node); 

	return 0;
}




