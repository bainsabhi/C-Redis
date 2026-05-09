#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#include <stdint.h>

typedef struct {
	char key[256];
	char value[1024];
	int in_use;
	int64_t expires_at_ms;
}Slot;

//clock_gettime(CLOCK_MONOTONIC, &monotime);
int64_t now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec*1000 + (int64_t)t.tv_nsec/1000000;
}
static Slot store [1024]; // global store for individual threads to share
void* handle_mul_clients(void *arg)
	 {
		int client_fd = *(int*)arg;
		free(arg);
		const char *response = "+PONG\r\n";
		char buff [1024];
		int n = recv(client_fd, buff, sizeof(buff),0);
		while (n > 0)
		{
			char *endptr;
			// return if the first byte is invalid
			 if (buff[0] != '*') return NULL;
			// parse the number of command arguments
			 long cmd_count = strtol(&buff[1], &endptr, 10);
			
			//now we extract the command length
			// skip 3 is trick to move pass RESP formatters
			endptr = endptr+3;
			long cmd_length = strtol(endptr, &endptr,10);

			//now we move the first letter of the command
			//and then compare if the string is echo or ping
			endptr = endptr+2;
			char *cmd = endptr;
			if(cmd_length == 4  && strncasecmp(cmd,"PING",4)== 0)
			{
				// we send PONG
				send(client_fd, "+PONG\r\n", 7,0);
			}

			if(cmd_length == 4  && strncasecmp(cmd,"ECHO",4)== 0)
			{
				// we need to send the actual response
				// we are at first letter of command before this
				// we add command length and skip +3 trick to get to message length
				endptr = endptr + cmd_length + 3;
				long mes_length = strtol(endptr, &endptr,10);
				
				// endptr was at \r after last strtol, we add two to move to message first letter
				endptr +=2;
				char* mes = endptr;
				char reply[1024];
				int n = snprintf(reply, sizeof(reply),
								"$%ld\r\n%.*s\r\n",
								mes_length, (int)mes_length, mes);
				send(client_fd, reply, n, 0);
				//send(client_fd, "+PONG\r\n", 7,0);
			}

			if(cmd_length == 3  && strncasecmp(cmd,"GET",3)== 0)
			{
				// we need to send the actual response
				// we are at first letter of command before this
				// we add command length and skip +3 trick to get to message length
				endptr = endptr + cmd_length + 3;
				long search_key_length = strtol(endptr, &endptr,10);
				
				// endptr was at \r after last strtol, we add two to move to message first letter
				endptr +=2;
				char* search_key = endptr;
				char key_reply [1024];


				int found = 0;
				int64_t time_now = now_ms(); // time to loop through all 1024 entries is barely 1ms or under on modern CPU
				for (int i = 0; i<=1023; i++){
					if (store[i].in_use == 1)
					{
						if  ((time_now < store[i].expires_at_ms) || store[i].expires_at_ms == 0)
						{
							size_t stored_len = strlen(store[i].key);
							size_t val_len = strlen(store[i].value);
							if (stored_len == search_key_length && memcmp(store[i].key, search_key , search_key_length) == 0){
								int reply_len = snprintf(key_reply, sizeof(key_reply),"$%zu\r\n%s\r\n", val_len, store[i].value);
								send(client_fd, key_reply,reply_len,0 );
								found = 1;
								break;
							}
						}
						else {
							store[i].in_use = 0; // if it has expired we make the slot available for use again
						}
					}
					
				}
				if (found == 0){
					send(client_fd, "$-1\r\n",5,0); //reply based on if the key-value was found or not
				}
			}

			if(cmd_length == 3  && strncasecmp(cmd,"SET",3)== 0)
			{
				// we need to send the actual response
				// we are at first letter of command before this
				// we add command length and skip +3 trick to get to key length
				endptr = endptr + cmd_length + 3;
				long key_length = strtol(endptr, &endptr,10);
				endptr +=2;
				// endptr was at \r after last strtol, we add two to move to key_string first letter

				char* key_ptr = endptr;
				char key_string[256];
				memcpy(key_string, key_ptr, key_length);
				key_string[key_length] = '\0';

				//in C pointers pass by reference, so fn could move the pointer around, it's only a copy
				// endptr was at first letter of key_strinrg
				// we will be at the first letter of the value 
				endptr = endptr + key_length + 3;
				long value_length = strtol(endptr, &endptr, 10);
				endptr += 2; // go the actual value_string first letter
				char* value_ptr = endptr;
				char value_string[1024];
				memcpy(value_string, value_ptr, value_length);
				value_string[value_length] = '\0';
				
				long px_val = 0;
				if (cmd_count ==5)
				{
					endptr += value_length +3; // this moves past value and \r\n\$ before PX block
					long px_cmd = strtol(endptr, &endptr,10);
					endptr += 2; // moves to first byte in PX block i.e at P in PX
					if (px_cmd ==2 && strncasecmp(endptr, "PX", 2)==0)
					{
						endptr +=2; // skip past  "PX"
						endptr += 3; // skipped \r\n$
						px_val = strtol(endptr, &endptr, 10);
					}
				}	

				for (int i = 0; i<=1023 ; i++)
				{
					if (store[i].in_use == 0){
						memcpy(store[i].key,key_string,key_length);
						memcpy(store[i].value, value_string, value_length);
						store[i].in_use = 1;
						store[i].expires_at_ms = (px_val == 0) ? 0: now_ms()+ (int64_t)px_val;

						send(client_fd,"+OK\r\n", 5, 0 );
						break;
					}
				}
				
			}
			
			//send(client_fd, response, strlen(response), 0);
			n = recv(client_fd, buff, sizeof(buff),0);
		}
		if (n == 0)
		{
			printf("client connection closed gracefully");
		}
		if (n == -1) 
		{
			printf("Connection error %s\n",strerror(errno));
		}
		close(client_fd);		
			
		return NULL;
	 }

int main() {
	// Disable output buffering
	setbuf(stdout, NULL);
	setbuf(stderr, NULL);
	
	// You can use print statements as follows for debugging, they'll be visible when running tests.
	printf("Logs from your program will appear here!\n");

	// Uncomment the code below to pass the first stage
	
	 int server_fd;
	 socklen_t client_addr_len;
	 struct sockaddr_in client_addr;
	
	 server_fd = socket(AF_INET, SOCK_STREAM, 0);
	 if (server_fd == -1) {
	 	printf("Socket creation failed: %s...\n", strerror(errno));
	 	return 1;
	 }
	
	 // Since the tester restarts your program quite often, setting SO_REUSEADDR
	 // ensures that we don't run into 'Address already in use' errors
	 int reuse = 1;
	 if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
	 	printf("SO_REUSEADDR failed: %s \n", strerror(errno));
	 	return 1;
	 }
	
	 struct sockaddr_in serv_addr = { .sin_family = AF_INET ,
	 								 .sin_port = htons(6379),
	 								 .sin_addr = { htonl(INADDR_ANY) },
	 								};
	
	 if (bind(server_fd, (struct sockaddr *) &serv_addr, sizeof(serv_addr)) != 0) {
	 	printf("Bind failed: %s \n", strerror(errno));
	 	return 1;
	 }
	
	 int connection_backlog = 5;
	 if (listen(server_fd, connection_backlog) != 0) {
	 	printf("Listen failed: %s \n", strerror(errno));
	 	return 1;
	 }
	
	 printf("Waiting for a client to connect...\n");
	 //client_addr_len = sizeof(client_addr);

	

	 while(1)
	 {
		 socklen_t client_addr_len = sizeof(client_addr);   // ← reset every iteration
		int client_fd = accept(server_fd, (struct sockaddr *) &client_addr, &client_addr_len);
		if (client_fd == -1)
		{
			printf("Connection failed for accept() %s",strerror(errno));
			close(client_fd);
			continue;
		}	
		printf("Client connected\n");
		int *fd_ptr = (int*) malloc(sizeof(int));
		*fd_ptr = client_fd;
		pthread_t tid;
        pthread_create(&tid, NULL, handle_mul_clients, fd_ptr);
        pthread_detach(tid);
	}
		close(server_fd);

	return 0;
}
