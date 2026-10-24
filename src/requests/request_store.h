#ifndef REQUEST_STORE_H
#define REQUEST_STORE_H
#include "http_client.h"
#define STORE_MAX 40
#define COLLECTION_MAX 12
#define HISTORY_MAX 30
#define STORE_URL 2048
#define STORE_BODY 8192
#define STORE_NAME 80
typedef struct { char name[STORE_NAME]; char collection[STORE_NAME]; HttpMethod method; char url[STORE_URL]; char body[STORE_BODY]; char headers[STORE_BODY]; char params[STORE_BODY]; } StoredRequest;
typedef struct { HttpMethod method; char url[STORE_URL]; long status; } HistoryEntry;
extern StoredRequest savedRequests[STORE_MAX];
extern int savedCount;
extern char collections[COLLECTION_MAX][STORE_NAME];
extern int collectionCount;
extern HistoryEntry history[HISTORY_MAX];
extern int historyCount;
void Store_Load(void);
int Store_Save(void);
int Store_Add(const StoredRequest *item);
int Store_AddCollection(const char *name);
int Store_RenameCollection(int index, const char *newName);
int Store_DeleteCollection(int index);
int Store_RenameRequest(int index, const char *name);
int Store_DeleteRequest(int index);
void Store_AddHistory(HttpMethod method, const char *url, long status);
/* Portable JSON backup. Import merges, skips identical entries and is transactional in memory. */
int Store_ExportJSON(const char *path);
int Store_ImportJSON(const char *path);
#endif
