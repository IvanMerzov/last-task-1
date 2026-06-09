#include <stdio.h>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>


#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>

#include <netinet/udp.h>
#include <arpa/inet.h>
#include <stdint.h>
#include <time.h>

typedef struct client {
    struct in_addr ip;
    uint16_t port;
    
    int counter;
    struct client *next;
} client_t;

client_t *clients = NULL;

int running = 1;

struct ip_header {
#if __BYTE_ORDER == __LITTLE_ENDIAN
    unsigned char ip_hl:4;
    unsigned char ip_v:4;

#elif __BYTE_ORDER == __BIG_ENDIAN
    unsigned char ip_v:4;
    unsigned char ip_hl:4;

#endif
    uint8_t ip_tos;
    uint16_t ip_len;
    uint16_t ip_id;
    uint16_t ip_off;
    uint8_t ip_ttl;
    uint8_t ip_p;
    uint16_t ip_sum;
    struct in_addr ip_src;
    struct in_addr ip_dst;
};

struct udp_header {
    uint16_t uh_sport;
    uint16_t uh_dport;
    uint16_t uh_ulen;
    uint16_t uh_sum;
};

struct ps_header {
    uint32_t source_address;
    uint32_t dest_address;
    uint8_t placeholder;
    uint8_t protocol;
    uint16_t udp_length;
};

uint16_t checksum_calc(uint16_t *buffer, int length) {
    uint32_t sum = 0;
    while (length > 1) {
        sum += *buffer++;
        length -= 2;
    }
    if (length == 1) {
        sum += *(uint8_t *)buffer;
    }
   
    sum = (sum >> 16) + (sum & 0xFFFF);
   
    sum += (sum >> 16);
   
    return (uint16_t)(~sum);
}

void handle_signal(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
       
        printf("\nShutting down server...\n");
        
        running = 0;
    }
}

client_t *find_client(struct in_addr ip, uint16_t port) {
    client_t *curr = clients;
  
    while (curr) {
        if (curr->ip.s_addr == ip.s_addr && curr->port == port) return curr;
        curr = curr->next;
    }
    return NULL;
}

void add_or_update_client(struct in_addr ip, uint16_t port, int is_close_msg) {
    client_t *client = find_client(ip, port);
    if (is_close_msg) {
        if (client) {
            client_t *curr = clients;
            client_t *prev = NULL;
            while (curr) {
                if (curr->ip.s_addr == ip.s_addr && curr->port == port) {
                    if (prev) prev->next = curr->next;
                    else clients = curr->next;
                    free(curr);
                    printf("Client %s:%d removed (counter reset)\n", inet_ntoa(ip), port);
                    break;
                }
                prev = curr;
              
                curr = curr->next;
            }
        }
    } else {
        if (!client) {
            client = malloc(sizeof(client_t));
            client->ip = ip;
            client->port = port;
            client->counter = 1;
            client->next = clients;
            clients = client;
            printf("New client %s:%d, counter = 1\n", inet_ntoa(ip), port);
        } else {
            client->counter++;
            printf("Client %s:%d, counter = %d\n", inet_ntoa(ip), port, client->counter);
        }
    }
}

int main() {
    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);
    srand(time(NULL));
    
    int sock = socket(AF_INET, SOCK_RAW, IPPROTO_UDP);
    if (sock < 0) {
        perror("socket");
        return 1;
    }
    
    
    int one = 1;
    if (setsockopt(sock, IPPROTO_IP, IP_HDRINCL, &one, sizeof(one)) < 0) {
        perror("setsockopt IP_HDRINCL");
        close(sock);
        return 1;
    }
    
    printf("Server started on port %d\n", 7777);
    
    char buffer[4096];
    while (running) {
        memset(buffer, 0, 4096);
        struct sockaddr_in addr;
 socklen_t addr_len = sizeof(addr);
        
        int recv_len = recvfrom(sock, buffer, 4096, 0, (struct sockaddr *)&addr, &addr_len);
        if (recv_len < 0) {
            if (running) perror("recvfrom");
            continue;
    }
        
        struct ip_header *ip = (struct ip_header *)buffer;
        size_t ip_header_len = ip->ip_hl * 4;
        
        if (ip->ip_p != IPPROTO_UDP) continue;
        
        struct udp_header *udp = (struct udp_header *)(buffer + ip_header_len);
 uint16_t src_port = ntohs(udp->uh_sport);
        
        uint16_t dst_port = ntohs(udp->uh_dport);
        
        if (dst_port != 7777) continue;
        
        char *data = buffer + ip_header_len + sizeof(struct udp_header);
        
        int data_len = recv_len - (int)ip_header_len - sizeof(struct udp_header);
        if (data_len <= 0) {
            continue;
            }
        data[data_len] = '\0';
        
        struct in_addr client_ip = ip->ip_src;
        struct in_addr server_ip = ip->ip_dst; 
        
        printf("Received: '%s' from %s:%d\n", data, inet_ntoa(client_ip), src_port);
        
        if (strcmp(data, "CLOSE") == 0) {
            add_or_update_client(client_ip, src_port, 1);
            continue;
        }
        
        client_t *client = find_client(client_ip, src_port);
     int counter = client ? client->counter : 0;
        
        char response[4096];
        if (counter == 0) {
            add_or_update_client(client_ip, src_port, 0);
            snprintf(response, sizeof(response), "%s 1", data);
        } else {
            add_or_update_client(client_ip, src_port, 0);
            snprintf(response, sizeof(response), "%s %d", data, client->counter);
        }
        
        char packet[4096];
        memset(packet, 0, 4096);
        
        struct ip_header *rip = (struct ip_header *)packet;
        
        struct udp_header *rudp = (struct udp_header *)(packet + sizeof(struct ip_header));
        char *rpayload = packet + sizeof(struct ip_header) + sizeof(struct udp_header);
        
        int resp_len = strlen(response);
        
        rudp->uh_sport = htons(7777);
        
        rudp->uh_dport = htons(src_port);
        rudp->uh_ulen = htons(sizeof(struct udp_header) + resp_len);
        
        rudp->uh_sum = 0;
        memcpy(rpayload, response, resp_len);
        
        
        struct ps_header pseudo;
        pseudo.source_address = server_ip.s_addr;
        pseudo.dest_address = client_ip.s_addr;
       
        pseudo.placeholder = 0;
        pseudo.protocol = IPPROTO_UDP;
        pseudo.udp_length = htons(sizeof(struct udp_header) + resp_len);
        
        int total_udp = sizeof(struct udp_header) + resp_len;  
     char *udp_data = malloc(total_udp);
        
        memcpy(udp_data, rudp, sizeof(struct udp_header));
        memcpy(udp_data + sizeof(struct udp_header), rpayload, resp_len);
        
        int pseudo_size = sizeof(struct ps_header) + total_udp;
        char *pseudo_buf = malloc(pseudo_size);
        
        memcpy(pseudo_buf, &pseudo, sizeof(struct ps_header));
        memcpy(pseudo_buf + sizeof(struct ps_header), udp_data, total_udp);
        
        rudp->uh_sum = checksum_calc((uint16_t *)pseudo_buf, pseudo_size);
        
        free(udp_data);
        free(pseudo_buf);
        
        rip->ip_v = 4;
        rip->ip_hl = 5;
        rip->ip_tos = 0;
        
        rip->ip_len = htons(sizeof(struct ip_header) + sizeof(struct udp_header) + resp_len);
        rip->ip_id = htons(rand() % 65535);
        
    
        rip->ip_off = 0;
        rip->ip_ttl = 64;
        rip->ip_p = IPPROTO_UDP;
        rip->ip_sum = 0;
        
        rip->ip_src = server_ip;
        rip->ip_dst = client_ip;
        rip->ip_sum = checksum_calc((uint16_t *)rip, sizeof(struct ip_header));
        
        struct sockaddr_in dest;
        
        dest.sin_family = AF_INET;
        dest.sin_addr = client_ip;
        dest.sin_port = htons(src_port);
        
        int packet_len = ntohs(rip->ip_len);
        if (sendto(sock, packet, packet_len, 0, (struct sockaddr *)&dest, sizeof(dest)) < 0) {
         
           perror("send to response failed");
        } 
        else {
            printf("Sent response: '%s'\n", response);
        }
    }
    
    client_t *curr = clients;
    
    while (curr) {
        client_t *next = curr->next;
        
        free(curr);
        curr = next;
    }
    close(sock);
   
    return 0;
}
       