#include <arpa/inet.h>
#include <ctype.h>
#include <netdb.h>      /* struct hostent, gethostbyname */
#include <netinet/in.h> /* struct sockaddr_in, struct sockaddr */
#include <stdio.h>      /* printf, sprintf */
#include <stdlib.h>     /* exit, atoi, malloc, free */
#include <string.h>     /* memcpy, memset */
#include <sys/socket.h> /* socket, connect */
#include <unistd.h>     /* read, write, close */

#include "parson.h"

#define HOST "63.32.125.183"
#define PORT 8081
#define BUFLEN 4096
#define LINELEN 1000
#define HEADER_TERMINATOR "\r\n\r\n"
#define HEADER_TERMINATOR_SIZE (sizeof(HEADER_TERMINATOR) - 1)
#define CONTENT_LENGTH "Content-Length: "
#define CONTENT_LENGTH_SIZE (sizeof(CONTENT_LENGTH) - 1)

typedef struct {
  char *data;
  size_t size;
} buffer;

buffer buffer_init(void);
buffer buffer_init(void) {
  buffer buffer;

  buffer.data = NULL;
  buffer.size = 0;

  return buffer;
}

void buffer_destroy(buffer *buffer) {
  if (buffer->data != NULL) {
    free(buffer->data);
    buffer->data = NULL;
  }

  buffer->size = 0;
}

int buffer_is_empty(buffer *buffer) { return buffer->data == NULL; }

void buffer_add(buffer *buffer, const char *data, size_t data_size) {
  if (buffer->data != NULL) {
    buffer->data =
        realloc(buffer->data, (buffer->size + data_size) * sizeof(char));
  } else {
    buffer->data = calloc(data_size, sizeof(char));
  }

  memcpy(buffer->data + buffer->size, data, data_size);

  buffer->size += data_size;
}

int buffer_find(buffer *buffer, const char *data, size_t data_size) {
  if (data_size > buffer->size) return -1;

  size_t last_pos = buffer->size - data_size + 1;

  for (size_t i = 0; i < last_pos; ++i) {
    size_t j;

    for (j = 0; j < data_size; ++j) {
      if (buffer->data[i + j] != data[j]) {
        break;
      }
    }

    if (j == data_size) return i;
  }

  return -1;
}

int buffer_find_insensitive(buffer *buffer, const char *data,
                            size_t data_size) {
  if (data_size > buffer->size) return -1;

  size_t last_pos = buffer->size - data_size + 1;

  for (size_t i = 0; i < last_pos; ++i) {
    size_t j;

    for (j = 0; j < data_size; ++j) {
      if (tolower(buffer->data[i + j]) != tolower(data[j])) {
        break;
      }
    }

    if (j == data_size) return i;
  }

  return -1;
}

void error(const char *msg) {
  perror(msg);
  exit(0);
}

void compute_message(char *message, const char *line) {
  strcat(message, line);
  strcat(message, "\r\n");
}

int open_connection(char *host_ip, int portno, int ip_type, int socket_type,
                    int flag) {
  struct sockaddr_in serv_addr;
  int sockfd = socket(ip_type, socket_type, flag);
  if (sockfd < 0) error("ERROR opening socket");

  memset(&serv_addr, 0, sizeof(serv_addr));
  serv_addr.sin_family = ip_type;
  serv_addr.sin_port = htons(portno);
  inet_aton(host_ip, &serv_addr.sin_addr);

  /* connect the socket */
  if (connect(sockfd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0)
    error("ERROR connecting");

  return sockfd;
}

void close_connection(int sockfd) { close(sockfd); }

void send_to_server(int sockfd, char *message) {
  int bytes, sent = 0;
  int total = strlen(message);

  do {
    bytes = write(sockfd, message + sent, total - sent);
    if (bytes < 0) {
      error("ERROR writing message to socket");
    }

    if (bytes == 0) {
      break;
    }

    sent += bytes;
  } while (sent < total);
}

char *receive_from_server(int sockfd) {
  char response[BUFLEN];
  buffer buffer = buffer_init();
  int header_end = 0;
  int content_length = 0;

  do {
    int bytes = read(sockfd, response, BUFLEN);

    if (bytes < 0) {
      error("ERROR reading response from socket");
    }

    if (bytes == 0) {
      break;
    }

    buffer_add(&buffer, response, (size_t)bytes);

    header_end =
        buffer_find(&buffer, HEADER_TERMINATOR, HEADER_TERMINATOR_SIZE);

    if (header_end >= 0) {
      header_end += HEADER_TERMINATOR_SIZE;

      int content_length_start =
          buffer_find_insensitive(&buffer, CONTENT_LENGTH, CONTENT_LENGTH_SIZE);

      if (content_length_start < 0) {
        continue;
      }

      content_length_start += CONTENT_LENGTH_SIZE;
      content_length = strtol(buffer.data + content_length_start, NULL, 10);
      break;
    }
  } while (1);
  size_t total = content_length + (size_t)header_end;

  while (buffer.size < total) {
    int bytes = read(sockfd, response, BUFLEN);

    if (bytes < 0) {
      error("ERROR reading response from socket");
    }

    if (bytes == 0) {
      break;
    }

    buffer_add(&buffer, response, (size_t)bytes);
  }
  buffer_add(&buffer, "", 1);
  return buffer.data;
}

char *read_line(void) {
  char *line = malloc(LINELEN);
  if (fgets(line, LINELEN, stdin) == NULL) {
    free(line);
    return NULL;
  }
  line[strlen(line) - 1] = '\0';
  return line;
}
//
// functii comenzi
//

void admin_login(char **cookie, int sockfd) {
  printf("username=");
  char *username_line = read_line();
  printf("password=");
  char *password_line = read_line();
  // facem copierea ca sa nu avem surprize la format
  char username[50], password[50];
  strcpy(username, username_line);
  strcpy(password, password_line);
  free(username_line);
  free(password_line);

  JSON_Value *val = json_value_init_object();
  JSON_Object *obj = json_value_get_object(val);
  json_object_set_string(obj, "username", username);
  json_object_set_string(obj, "password", password);
  char *json_str = json_serialize_to_string(val);

  char message[BUFLEN] = "";
  compute_message(message, "POST /api/v1/tema/admin/login HTTP/1.1");
  compute_message(message, "Host: " HOST);
  compute_message(message, "Content-Type: application/json");

  char content_len[100];
  sprintf(content_len, "Content-Length: %zu", strlen(json_str));
  compute_message(message, content_len);
  compute_message(message, "");

  strcat(message, json_str);
  strcat(message, "\r\n");

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);
  // luam doar cookieul efectiv din raspuns
  if (strstr(response, "Set-Cookie:")) {
    char *set_cookie =
        strstr(response, "Set-Cookie: ") + strlen("Set-Cookie: ");
    char *end = strstr(set_cookie, ";");
    *end = '\0';
    *cookie = malloc(strlen(set_cookie) + 1);
    strcpy(*cookie, set_cookie);
    printf("SUCCESS: Admin autentificat cu succes\n");
  } else {
    printf("ERROR: Autentificare esuata\n");
  }
  json_free_serialized_string(json_str);
  json_value_free(val);
  free(response);
}

void admin_logout(char **cookie, int sockfd) {
  char message[BUFLEN] = "";
  compute_message(message, "GET /api/v1/tema/admin/logout HTTP/1.1");
  compute_message(message, "Host: " HOST);

  if (*cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", *cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
  } else if (strstr(response, "200 OK")) {
    printf("SUCCESS: Deconectare reusita\n");

    if (*cookie != NULL) {
      free(*cookie);
      *cookie = NULL;
    }
  } else {
    printf("ERROR: Deconectare esuata\n");
  }

  free(response);
}

void admin_add_user(char *cookie, int sockfd) {
  printf("username=");
  char *username_line = read_line();
  printf("password=");
  char *password_line = read_line();

  char username[50], password[50];
  strcpy(username, username_line);
  strcpy(password, password_line);
  free(username_line);
  free(password_line);

  JSON_Value *val = json_value_init_object();
  JSON_Object *obj = json_value_get_object(val);
  json_object_set_string(obj, "username", username);
  json_object_set_string(obj, "password", password);
  char *json_str = json_serialize_to_string(val);

  char message[BUFLEN] = "";
  compute_message(message, "POST /api/v1/tema/admin/users HTTP/1.1");
  compute_message(message, "Host: " HOST);
  compute_message(message, "Content-Type: application/json");

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  char content_len[100];
  sprintf(content_len, "Content-Length: %zu", strlen(json_str));
  compute_message(message, content_len);
  compute_message(message, "");

  strcat(message, json_str);

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
  } else if (strstr(response, "201 CREATED") || strstr(response, "200 OK")) {
    printf("SUCCESS: Utilizator adaugat cu succes\n");
  } else {
    printf("ERROR: Nu s-a putut adauga utilizatorul\n");
  }

  json_free_serialized_string(json_str);
  json_value_free(val);
  free(response);
}

void get_users(char *cookie, int sockfd) {
  char message[BUFLEN] = "";
  compute_message(message, "GET /api/v1/tema/admin/users HTTP/1.1");
  compute_message(message, "Host: " HOST);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");
  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);
  // cautam inceputul bodyului din json
  char *body = strstr(response, "\r\n\r\n");
  // facem parsarea
  if (body) {
    body += 4;

    JSON_Value *root_value = json_parse_string(body);
    JSON_Array *users = NULL;

    if (json_value_get_type(root_value) == JSONArray) {
      users = json_value_get_array(root_value);
    } else if (json_value_get_type(root_value) == JSONObject) {
      JSON_Object *root_obj = json_value_get_object(root_value);
      users = json_object_get_array(root_obj, "users");
    }

    size_t user_count = json_array_get_count(users);
    printf("SUCCESS: Lista utilizatorilor\n");
    for (size_t i = 0; i < user_count; i++) {
      JSON_Object *user = json_array_get_object(users, i);
      const char *username = json_object_get_string(user, "username");
      const char *password = json_object_get_string(user, "password");

      if (username && password) {
        printf("#%zu %s:%s\n", i + 1, username, password);
      }
    }

    json_value_free(root_value);
  } else {
    printf("ERROR: No response body\n");
  }

  free(response);
}

void admin_delete_user(char *cookie, int sockfd) {
  printf("username=");
  char *username_line = read_line();

  char username[50];
  strcpy(username, username_line);

  free(username_line);

  char url[BUFLEN];
  sprintf(url, "DELETE /api/v1/tema/admin/users/%s HTTP/1.1", username);
  char message[BUFLEN] = "";
  compute_message(message, url);
  compute_message(message, "Host: " HOST);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
  } else if (strstr(response, "200 OK") || strstr(response, "204 NO CONTENT")) {
    printf("SUCCESS: Utilizator sters cu succes\n");
  } else {
    printf("ERROR: Nu s-a putut sterge utilizatorul\n");
  }

  free(response);
}

void user_login(int sockfd, char **cookie) {
  if (*cookie != NULL) {
    free(*cookie);
    *cookie = NULL;
  }

  printf("admin_username=");
  char *admin_username_line = read_line();
  printf("username=");
  char *username_line = read_line();
  printf("password=");
  char *password_line = read_line();

  char admin_username[50], username[50], password[50];

  strcpy(admin_username, admin_username_line);
  strcpy(username, username_line);
  strcpy(password, password_line);

  free(admin_username_line);
  free(username_line);
  free(password_line);

  JSON_Value *val = json_value_init_object();
  JSON_Object *obj = json_value_get_object(val);
  json_object_set_string(obj, "admin_username", admin_username);
  json_object_set_string(obj, "username", username);
  json_object_set_string(obj, "password", password);
  char *json_str = json_serialize_to_string(val);

  char message[BUFLEN] = "";
  compute_message(message, "POST /api/v1/tema/user/login HTTP/1.1");
  compute_message(message, "Host: " HOST);
  compute_message(message, "Content-Type: application/json");

  char content_len[100];
  sprintf(content_len, "Content-Length: %zu", strlen(json_str));
  compute_message(message, content_len);
  compute_message(message, "");

  strcat(message, json_str);

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
  } else if (strstr(response, "200 OK") || strstr(response, "200 OK")) {
    char *cookie_start = strstr(response, "Set-Cookie: ");
    if (cookie_start) {
      cookie_start += 12;
      char *cookie_end = strchr(cookie_start, ';');
      if (cookie_end) {
        *cookie = (char *)malloc(cookie_end - cookie_start + 1);
        strncpy(*cookie, cookie_start, cookie_end - cookie_start);
        // salvam cookieul de user
        (*cookie)[cookie_end - cookie_start] = '\0';
        printf("SUCCESS: Autentificare reusita\n");
      }
    } else {
      printf("ERROR: No cookie in response\n");
    }
  } else {
    printf("ERROR: Autentificare esuata\n");
  }

  json_free_serialized_string(json_str);
  json_value_free(val);
  free(response);
}

void get_access(char *cookie, char *token, int sockfd) {
  if (cookie == NULL) {
    printf("ERROR: You must be logged in to access the library\n");
    return;
  }

  char message[BUFLEN] = "";
  compute_message(message, "GET /api/v1/tema/library/access HTTP/1.1");
  compute_message(message, "Host: " HOST);

  char cookie_header[BUFLEN];
  sprintf(cookie_header, "Cookie: %s", cookie);
  compute_message(message, cookie_header);

  compute_message(message, "");

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  char *json_start = strstr(response, "\r\n\r\n");
  if (json_start) {
    json_start += 4;  // Skip \r\n\r\n

    JSON_Value *root_value = json_parse_string(json_start);
    JSON_Object *root_object = json_value_get_object(root_value);
    const char *jwt = json_object_get_string(root_object, "token");
    if (jwt) {
      strcpy(token, jwt);
      printf("SUCCESS: Token JWT primit\n");
    }

    json_value_free(root_value);
  }

  free(response);
}

void get_movies(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first \n");
    return;
  }

  char message[BUFLEN] = "";
  compute_message(message, "GET /api/v1/tema/library/movies HTTP/1.1");
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");
  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (strstr(response, "200 OK")) {
    char *json_start = strstr(response, "[");
    if (json_start) {
      printf("SUCCESS: Lista filmelor\n");

      char *current = json_start;
      int movie_count = 0;
      while (1) {
        // gasim urm movie
        current = strstr(current, "{\"id\":");
        if (current == NULL) break;

        current += 6;  // mergem peste  {"id":
        int id = atoi(current);

        // luam titlul
        char *title_start = strstr(current, "\"title\":\"");
        if (!title_start) break;

        title_start += 9;  // peste "title":"
        char *title_end = strchr(title_start, '"');
        if (!title_end) break;

        // extragem titlul
        int title_length = title_end - title_start;
        char title[256] = {0};
        strncpy(title, title_start, title_length);
        title[title_length] = '\0';
        printf("#%d %s\n", id, title);
        movie_count++;
        // mergem la urm movie
        current = title_end + 1;
      }

      if (movie_count == 0) {
        printf("No movies found in the library\n");
      }
    }
  }
  free(response);
}

void add_movie(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first\n");
    return;
  }

  char title[100], description[200];
  int year;
  double rating;

  printf("title=");
  fgets(title, 100, stdin);
  title[strlen(title) - 1] = 0;

  printf("year=");
  scanf("%d", &year);
  getchar();

  printf("description=");
  fgets(description, 200, stdin);
  description[strlen(description) - 1] = '\0';

  printf("rating=");
  scanf("%lf", &rating);
  getchar();

  JSON_Value *root_value = json_value_init_object();
  JSON_Object *root_object = json_value_get_object(root_value);

  json_object_set_string(root_object, "title", title);
  json_object_set_number(root_object, "year", year);
  json_object_set_string(root_object, "description", description);
  json_object_set_number(root_object, "rating", rating);

  char *serialized_string = json_serialize_to_string(root_value);

  char message[BUFLEN] = "";
  compute_message(message, "POST /api/v1/tema/library/movies HTTP/1.1");
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "Content-Type: application/json");
  char content_length[30];
  sprintf(content_length, "Content-Length: %lu", strlen(serialized_string));
  compute_message(message, content_length);

  compute_message(message, "");
  compute_message(message, serialized_string);
  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
    json_free_serialized_string(serialized_string);
    json_value_free(root_value);
    return;
  }

  if (strstr(response, "200 OK") || strstr(response, "201 CREATED")) {
    printf("SUCCESS: Film adaugat\n");
  } else {
    printf("ERROR: Could not add movie\n");
  }

  json_free_serialized_string(serialized_string);
  json_value_free(root_value);
  free(response);
}

void update_movie(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first \n");
    return;
  }

  char title[100], description[200];
  int year;
  double rating;
  // PUT /api/v1/tema/library/movies/
  int movie_id;
  printf("id=");
  scanf("%d", &movie_id);
  getchar();

  char url[100];
  sprintf(url, "PUT /api/v1/tema/library/movies/%d HTTP/1.1", movie_id);

  printf("title=");
  fgets(title, 100, stdin);
  title[strlen(title) - 1] = 0;

  printf("year=");
  scanf("%d", &year);
  getchar();

  printf("description=");
  fgets(description, 200, stdin);
  description[strlen(description) - 1] = '\0';

  printf("rating=");
  scanf("%lf", &rating);
  getchar();

  JSON_Value *root_value = json_value_init_object();
  JSON_Object *root_object = json_value_get_object(root_value);

  json_object_set_string(root_object, "title", title);
  json_object_set_number(root_object, "year", year);
  json_object_set_string(root_object, "description", description);
  json_object_set_number(root_object, "rating", rating);

  char *serialized_string = json_serialize_to_string(root_value);

  char message[BUFLEN] = "";
  compute_message(message, url);
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "Content-Type: application/json");
  char content_length[30];
  sprintf(content_length, "Content-Length: %lu", strlen(serialized_string));
  compute_message(message, content_length);

  compute_message(message, "");
  compute_message(message, serialized_string);
  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
    json_free_serialized_string(serialized_string);
    json_value_free(root_value);
    return;
  }

  if (strstr(response, "200 OK") || strstr(response, "201 CREATED")) {
    printf("SUCCESS: Film adaugat\n");
  } else {
    printf("ERROR: Could not add movie\n");
  }

  json_free_serialized_string(serialized_string);
  json_value_free(root_value);
  free(response);
}

void user_logout(char **cookie, int sockfd) {
  char message[BUFLEN] = "";
  compute_message(message, "GET /api/v1/tema/user/logout HTTP/1.1");
  compute_message(message, "Host: " HOST);

  if (*cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", *cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");

  send_to_server(sockfd, message);

  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
    return;
  }

  if (strstr(response, "200 OK")) {
    printf("SUCCESS: Logout successful\n");

  } else {
    printf("ERROR: Logout failed\n");
  }
  free(*cookie);
  *cookie = NULL;
  free(response);
}

void delete_movie(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first \n");
    return;
  }

  int movie_id;
  printf("id=");
  scanf("%d", &movie_id);
  getchar();

  char url[100];
  sprintf(url, "DELETE /api/v1/tema/library/movies/%d HTTP/1.1", movie_id);

  char message[BUFLEN] = "";
  compute_message(message, url);
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");
  send_to_server(sockfd, message);

  char *response = receive_from_server(sockfd);

  if (strstr(response, "200 OK")) {
    printf("SUCCESS: Film sters cu succes");
  } else
    printf("ERROR: Filmul nu exista\n");

  free(response);
}

void get_movie(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first \n");
    return;
  }

  int movie_id;
  printf("id=");
  scanf("%d", &movie_id);
  getchar();

  char url[100];
  sprintf(url, "GET /api/v1/tema/library/movies/%d HTTP/1.1", movie_id);

  char message[BUFLEN] = "";
  compute_message(message, url);
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");
  send_to_server(sockfd, message);

  char *response = receive_from_server(sockfd);

  if (strstr(response, "200 OK")) {
    // extragem jsonul din response
    char *json_start = strstr(response, "{");
    if (json_start) {
      // parsare
      JSON_Value *root_value = json_parse_string(json_start);
      JSON_Object *root_object = json_value_get_object(root_value);

      // extragem detaliile movie
      const char *title = json_object_get_string(root_object, "title");
      int year = (int)json_object_get_number(root_object, "year");
      const char *description =
          json_object_get_string(root_object, "description");
      double rating = 0.0;
      const char *rating_str = json_object_get_string(root_object, "rating");
      if (rating_str != NULL) rating = atof(rating_str);

      printf("SUCCESS: Detalii film\n");
      printf("title: %s\n", title);
      printf("year: %d\n", year);
      printf("description: %s\n", description);
      printf("rating: %.1f\n", rating);

      json_value_free(root_value);
    }
  } else {
    printf("ERROR: Could not get movie details\n");
  }

  free(response);
}

void get_collections(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf(
        "ERROR: You need to get access to the library first (use "
        "get_access)\n");
    return;
  }

  char message[BUFLEN] = "";
  compute_message(message, "GET /api/v1/tema/library/collections HTTP/1.1");
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");
  send_to_server(sockfd, message);

  char *response = receive_from_server(sockfd);
  if (strstr(response, "200 OK")) {
    char *json_start = strstr(response, "[");
    if (json_start) {
      JSON_Value *root_value = json_parse_string(json_start);

      if (json_value_get_type(root_value) == JSONArray) {
        JSON_Array *collections = json_value_get_array(root_value);
        size_t collection_count = json_array_get_count(collections);

        printf("SUCCESS: Lista colecțiilor\n");

        if (collection_count == 0) {
          printf("No collections found\n");
        } else {
          for (size_t i = 0; i < collection_count; i++) {
            JSON_Object *collection = json_array_get_object(collections, i);

            int id = (int)json_object_get_number(collection, "id");
            const char *title = json_object_get_string(collection, "title");

            printf("#%d: %s\n", id, title);
          }
        }
      }

      json_value_free(root_value);
    }
  }

  free(response);
}

void add_movie_to_collection(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first \n");
    return;
  }

  int collection_id, movie_id;

  printf("collection_id=");
  scanf("%d", &collection_id);
  getchar();

  printf("movie_id=");
  scanf("%d", &movie_id);
  getchar();

  JSON_Value *root_value = json_value_init_object();
  JSON_Object *root_object = json_value_get_object(root_value);

  json_object_set_number(root_object, "id", movie_id);

  char *serialized_string = json_serialize_to_string(root_value);

  char url[100];
  sprintf(url, "POST /api/v1/tema/library/collections/%d/movies HTTP/1.1",
          collection_id);

  char message[BUFLEN] = "";
  compute_message(message, url);
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "Content-Type: application/json");
  char content_length[30];
  sprintf(content_length, "Content-Length: %lu", strlen(serialized_string));
  compute_message(message, content_length);

  compute_message(message, "");
  compute_message(message, serialized_string);

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
    json_free_serialized_string(serialized_string);
    json_value_free(root_value);
    return;
  }

  if (strstr(response, "200 OK") || strstr(response, "201 CREATED")) {
    printf("SUCCESS: Film adaugat in colectie\n");
  } else {
    printf("ERROR: Could not add movie to collection\n");
  }

  json_free_serialized_string(serialized_string);
  json_value_free(root_value);
  free(response);
}

void delete_movie_from_collection(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first \n");
    return;
  }

  int collection_id, movie_id;

  printf("collection_id=");
  scanf("%d", &collection_id);
  getchar();

  printf("movie_id=");
  scanf("%d", &movie_id);
  getchar();

  JSON_Value *root_value = json_value_init_object();
  JSON_Object *root_object = json_value_get_object(root_value);

  json_object_set_number(root_object, "id", movie_id);

  char *serialized_string = json_serialize_to_string(root_value);

  char url[100];
  sprintf(url, "DELETE /api/v1/tema/library/collections/%d/movies/%d HTTP/1.1",
          collection_id, movie_id);

  char message[BUFLEN] = "";
  compute_message(message, url);
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "Content-Type: application/json");
  char content_length[30];
  sprintf(content_length, "Content-Length: %lu", strlen(serialized_string));
  compute_message(message, content_length);

  compute_message(message, "");
  compute_message(message, serialized_string);

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (strstr(response, "200 OK") || strstr(response, "201 CREATED")) {
    printf("SUCCESS: Film sters din colectie\n");
  } else {
    printf("ERROR: Could not add movie to collection\n");
  }

  json_free_serialized_string(serialized_string);
  json_value_free(root_value);
  free(response);
}

void add_collection(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first \n");
    return;
  }

  char title[100];
  int num_movies, movie_ids[20];

  printf("title=");
  fgets(title, 100, stdin);
  title[strlen(title) - 1] = 0;

  printf("num_movies=");
  scanf("%d", &num_movies);
  getchar();

  for (int i = 0; i < num_movies; i++) {
    printf("movie_id[%d]=", i);
    scanf("%d", &movie_ids[i]);
    getchar();
  }

  JSON_Value *root_value = json_value_init_object();
  JSON_Object *root_object = json_value_get_object(root_value);

  json_object_set_string(root_object, "title", title);

  char *serialized_string = json_serialize_to_string(root_value);

  char message[BUFLEN] = "";
  compute_message(message, "POST /api/v1/tema/library/collections HTTP/1.1");
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "Content-Type: application/json");
  char content_length[30];
  sprintf(content_length, "Content-Length: %lu", strlen(serialized_string));
  compute_message(message, content_length);

  compute_message(message, "");
  compute_message(message, serialized_string);

  send_to_server(sockfd, message);
  char *response = receive_from_server(sockfd);

  if (response == NULL) {
    printf("ERROR: No response received\n");
    json_free_serialized_string(serialized_string);
    json_value_free(root_value);
    return;
  }

  if (strstr(response, "201 CREATED")) {
    int collection_id = -1;
    char *json_start = strstr(response, "{");

    if (json_start) {
      JSON_Value *resp_value = json_parse_string(json_start);
      if (json_value_get_type(resp_value) == JSONObject) {
        JSON_Object *resp_obj = json_value_get_object(resp_value);
        collection_id = (int)json_object_get_number(resp_obj, "id");
      }
      json_value_free(resp_value);
    }

    if (collection_id != -1) {
      printf("SUCCESS: Colectie adaugata cu ID: %d\n", collection_id);
      // adaugam manual cu metoda folosita si la add_movie_to_collec deoarece nu
      // putem da call direct la functie caci acolo e facut special pt a fi
      // comanda, mi s a parut mai usor asa
      int success_count = 0;
      for (int i = 0; i < num_movies; i++) {
        JSON_Value *movie_value = json_value_init_object();
        JSON_Object *movie_object = json_value_get_object(movie_value);
        json_object_set_number(movie_object, "id", movie_ids[i]);

        char *movie_json = json_serialize_to_string(movie_value);

        char url[100];
        sprintf(url, "POST /api/v1/tema/library/collections/%d/movies HTTP/1.1",
                collection_id);

        char movie_message[BUFLEN] = "";
        compute_message(movie_message, url);
        compute_message(movie_message, "Host: " HOST);
        compute_message(movie_message, auth_header);

        if (cookie != NULL) {
          char cookie_header[BUFLEN];
          sprintf(cookie_header, "Cookie: %s", cookie);
          compute_message(movie_message, cookie_header);
        }

        compute_message(movie_message, "Content-Type: application/json");
        sprintf(content_length, "Content-Length: %lu", strlen(movie_json));
        compute_message(movie_message, content_length);

        compute_message(movie_message, "");
        compute_message(movie_message, movie_json);

        send_to_server(sockfd, movie_message);
        char *movie_response = receive_from_server(sockfd);

        if (movie_response && (strstr(movie_response, "200 OK") ||
                               strstr(movie_response, "201 CREATED"))) {
          success_count++;
        }

        json_free_serialized_string(movie_json);
        json_value_free(movie_value);

        if (movie_response) {
          free(movie_response);
        }
      }

      printf("Added %d/%d movies to collection\n", success_count, num_movies);
    }
  } else {
    printf("ERROR: Could not add collection\n");
  }

  json_free_serialized_string(serialized_string);
  json_value_free(root_value);
  free(response);
}

void delete_collection(char *cookie, char *token, int sockfd) {
  // am redeschis conexiunea caci daca o tin deschisa asa de mult se corupe
  close_connection(sockfd);
  sockfd = open_connection(HOST, PORT, AF_INET, SOCK_STREAM, 0);
  int collection_id;
  printf("id=");
  scanf("%d", &collection_id);
  getchar();

  char url[100];
  sprintf(url, "DELETE /api/v1/tema/library/collections/%d HTTP/1.1",
          collection_id);
  char message[BUFLEN] = "";
  compute_message(message, url);
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");
  send_to_server(sockfd, message);

  char *response = receive_from_server(sockfd);
  if (strstr(response, "200 OK")) {
    printf("SUCCES: Colectie stearsa");
  } else {
    printf("ERROR: Nu exista colectia");
  }

  free(response);
}

void get_collection(char *cookie, char *token, int sockfd) {
  if (token == NULL) {
    printf("ERROR: You need to get access to the library first \n");
    return;
  }
  // GET /api/v1/tema/library/collections/
  int collection_id;
  printf("id=");
  scanf("%d", &collection_id);
  getchar();

  char url[100];
  sprintf(url, "GET /api/v1/tema/library/collections/%d HTTP/1.1",
          collection_id);
  char message[BUFLEN] = "";
  compute_message(message, url);
  compute_message(message, "Host: " HOST);

  char auth_header[BUFLEN];
  sprintf(auth_header, "Authorization: Bearer %s", token);
  compute_message(message, auth_header);

  if (cookie != NULL) {
    char cookie_header[BUFLEN];
    sprintf(cookie_header, "Cookie: %s", cookie);
    compute_message(message, cookie_header);
  }

  compute_message(message, "");
  send_to_server(sockfd, message);

  char *response = receive_from_server(sockfd);
  if (strstr(response, "200 OK")) {
    char *json_start = strstr(response, "{");
    if (json_start) {
      JSON_Value *root_value = json_parse_string(json_start);

      if (json_value_get_type(root_value) == JSONObject) {
        JSON_Object *collection = json_value_get_object(root_value);

        const char *title = json_object_get_string(collection, "title");
        const char *owner = json_object_get_string(collection, "owner");

        printf("SUCCESS: Detalii colectie\n");
        printf("title: %s\n", title);
        printf("owner: %s\n", owner);

        JSON_Array *movies = json_object_get_array(collection, "movies");
        size_t movie_count = json_array_get_count(movies);

        for (size_t i = 0; i < movie_count; i++) {
          JSON_Object *movie = json_array_get_object(movies, i);
          int movie_id = (int)json_object_get_number(movie, "id");
          const char *movie_title = json_object_get_string(movie, "title");
          printf("#%d: %s\n", movie_id, movie_title);
        }
      }

      json_value_free(root_value);
    }
  }

  free(response);
}

int main() {
  char *cookie = NULL;
  char token[200];
  int sockfd;
  sockfd = open_connection(HOST, PORT, AF_INET, SOCK_STREAM, 0);

  while (1) {
    char *command = read_line();
    if (command == NULL) {
      break;
    }

    if (strcmp(command, "login_admin") == 0)
      admin_login(&cookie, sockfd);
    else if (strcmp(command, "add_user") == 0)
      admin_add_user(cookie, sockfd);
    else if (strcmp(command, "get_users") == 0)
      get_users(cookie, sockfd);
    else if (strcmp(command, "delete_user") == 0)
      admin_delete_user(cookie, sockfd);
    else if (strcmp(command, "login") == 0)
      user_login(sockfd, &cookie);
    else if (strcmp(command, "logout_admin") == 0)
      admin_logout(&cookie, sockfd);
    else if (strcmp(command, "logout") == 0)
      user_logout(&cookie, sockfd);
    else if (strcmp(command, "get_access") == 0)
      get_access(cookie, token, sockfd);
    else if (strcmp(command, "get_movies") == 0)
      get_movies(cookie, token, sockfd);
    else if (strcmp(command, "add_movie") == 0)
      add_movie(cookie, token, sockfd);
    else if (strcmp(command, "update_movie") == 0)
      update_movie(cookie, token, sockfd);
    else if (strcmp(command, "get_movie") == 0)
      get_movie(cookie, token, sockfd);
    else if (strcmp(command, "delete_movie") == 0)
      delete_movie(cookie, token, sockfd);
    else if (strcmp(command, "get_collections") == 0)
      get_collections(cookie, token, sockfd);
    else if (strcmp(command, "add_collection") == 0)
      add_collection(cookie, token, sockfd);
    else if (strcmp(command, "get_collection") == 0)
      get_collection(cookie, token, sockfd);
    else if (strcmp(command, "add_movie_to_collection") == 0)
      add_movie_to_collection(cookie, token, sockfd);
    else if (strcmp(command, "delete_collection") == 0)
      delete_collection(cookie, token, sockfd);
    else if (strcmp(command, "delete_movie_from_collection") == 0)
      delete_movie_from_collection(cookie, token, sockfd);
    else if (strcmp(command, "exit") == 0) {
      free(command);
      break;
    }
    free(command);
  }
  close_connection(sockfd);
  if (cookie) free(cookie);
  return 0;
}