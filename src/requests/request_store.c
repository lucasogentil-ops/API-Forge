#include "request_store.h"
#include <cjson/cJSON.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>

StoredRequest savedRequests[STORE_MAX]; int savedCount;
char collections[COLLECTION_MAX][STORE_NAME]; int collectionCount;
HistoryEntry history[HISTORY_MAX]; int historyCount;
#define STORE_FILE "api-forge-requests.dat"

int Store_Save(void) {
 FILE *f=fopen(STORE_FILE,"wb"); if(!f)return 0;
 const char magic[8]={'A','F','S','T','O','R','E','1'};
 uint32_t sc=(uint32_t)savedCount, cc=(uint32_t)collectionCount;
 int ok=fwrite(magic,1,8,f)==8 && fwrite(&sc,sizeof(sc),1,f)==1 && fwrite(&cc,sizeof(cc),1,f)==1 && fwrite(savedRequests,sizeof(StoredRequest),sc,f)==sc && fwrite(collections,sizeof(collections[0]),cc,f)==cc;
 if(fclose(f)!=0)ok=0;
 return ok;
}
void Store_Load(void) {
 FILE *f=fopen(STORE_FILE,"rb"); if(!f)return;
 char magic[8]; uint32_t sc,cc;
 if(fread(magic,1,8,f)!=8 || memcmp(magic,"AFSTORE1",8)!=0 || fread(&sc,sizeof(sc),1,f)!=1 || fread(&cc,sizeof(cc),1,f)!=1 || sc>STORE_MAX || cc>COLLECTION_MAX) {fclose(f);return;}
 StoredRequest tmp[STORE_MAX]={0}; char names[COLLECTION_MAX][STORE_NAME]={0};
 if(fread(tmp,sizeof(StoredRequest),sc,f)!=sc || fread(names,sizeof(names[0]),cc,f)!=cc){fclose(f);return;}
 fclose(f);
 for(uint32_t i=0;i<sc;i++) {tmp[i].name[STORE_NAME-1]=0;tmp[i].collection[STORE_NAME-1]=0;tmp[i].url[STORE_URL-1]=0;tmp[i].body[STORE_BODY-1]=0;tmp[i].headers[STORE_BODY-1]=0;tmp[i].params[STORE_BODY-1]=0; if(tmp[i].method<HTTP_METHOD_GET || tmp[i].method>HTTP_METHOD_DELETE)return;}
 for(uint32_t i=0;i<cc;i++)names[i][STORE_NAME-1]=0;
 memcpy(savedRequests,tmp,sizeof(tmp)); memcpy(collections,names,sizeof(names));savedCount=(int)sc;collectionCount=(int)cc;
}
int Store_Add(const StoredRequest *item){if(!item || savedCount>=STORE_MAX)return 0; savedRequests[savedCount++]=*item; if(!Store_Save()){savedCount--;return 0;}return 1;}
int Store_AddCollection(const char *name){if(!name || !*name || collectionCount>=COLLECTION_MAX)return 0; for(int i=0;i<collectionCount;i++)if(strcmp(collections[i],name)==0)return 0;snprintf(collections[collectionCount++],STORE_NAME,"%s",name);if(!Store_Save()){collectionCount--;return 0;}return 1;}
void Store_AddHistory(HttpMethod method,const char *url,long status){if(historyCount==HISTORY_MAX)historyCount--;for(int i=historyCount;i>0;i--)history[i]=history[i-1];history[0]=(HistoryEntry){.method=method,.status=status};snprintf(history[0].url,STORE_URL,"%s",url?url:"");historyCount++;}
int Store_RenameCollection(int index, const char *newName)
{
    if (index < 0 || index >= collectionCount || !newName || !newName[0] ||
        strlen(newName) >= STORE_NAME) return 0;
    for (int i = 0; i < collectionCount; ++i)
        if (i != index && strcmp(collections[i], newName) == 0) return 0;
    char oldName[STORE_NAME];
    snprintf(oldName, sizeof(oldName), "%s", collections[index]);
    if (strcmp(oldName, newName) == 0) return 1;
    snprintf(collections[index], STORE_NAME, "%s", newName);
    for (int i = 0; i < savedCount; ++i)
        if (strcmp(savedRequests[i].collection, oldName) == 0)
            snprintf(savedRequests[i].collection, STORE_NAME, "%s", newName);
    if (Store_Save()) return 1;
    snprintf(collections[index], STORE_NAME, "%s", oldName);
    for (int i = 0; i < savedCount; ++i)
        if (strcmp(savedRequests[i].collection, newName) == 0)
            snprintf(savedRequests[i].collection, STORE_NAME, "%s", oldName);
    return 0;
}
int Store_DeleteCollection(int index)
{
    if (index < 0 || index >= collectionCount) return 0;
    char oldName[STORE_NAME];
    snprintf(oldName, sizeof(oldName), "%s", collections[index]);
    bool members[STORE_MAX] = {false};
    for (int i = 0; i < savedCount; ++i) {
        members[i] = strcmp(savedRequests[i].collection, oldName) == 0;
        if (members[i]) savedRequests[i].collection[0] = '\0';
    }
    for (int i = index; i < collectionCount - 1; ++i)
        memcpy(collections[i], collections[i + 1], STORE_NAME);
    --collectionCount;
    memset(collections[collectionCount], 0, STORE_NAME);
    if (Store_Save()) return 1;
    for (int i = collectionCount; i > index; --i)
        memcpy(collections[i], collections[i - 1], STORE_NAME);
    snprintf(collections[index], STORE_NAME, "%s", oldName);
    ++collectionCount;
    for (int i = 0; i < savedCount; ++i)
        if (members[i]) snprintf(savedRequests[i].collection, STORE_NAME, "%s", oldName);
    return 0;
}
int Store_RenameRequest(int index, const char *name)
{
    if (index < 0 || index >= savedCount || !name || !name[0] || strlen(name) >= STORE_NAME) return 0;
    char previous[STORE_NAME];
    memcpy(previous, savedRequests[index].name, STORE_NAME);
    snprintf(savedRequests[index].name, STORE_NAME, "%s", name);
    if (Store_Save()) return 1;
    memcpy(savedRequests[index].name, previous, STORE_NAME);
    return 0;
}
int Store_DeleteRequest(int index)
{
    if (index < 0 || index >= savedCount) return 0;
    StoredRequest *backup = malloc(sizeof(*backup));
    if (!backup) return 0;
    *backup = savedRequests[index];
    for (int i = index; i < savedCount - 1; i++) savedRequests[i] = savedRequests[i + 1];
    savedCount--;
    int ok = Store_Save();
    if (!ok) {
        for (int i = savedCount; i > index; i--) savedRequests[i] = savedRequests[i - 1];
        savedRequests[index] = *backup;
        savedCount++;
    }
    free(backup);
    return ok;
}

/* AF-030: portable, versioned JSON backup. */
static const char *methodNames[] = {"GET", "POST", "PUT", "PATCH", "DELETE"};

static int JsonString(cJSON *object, const char *key, char *dest, size_t capacity, int allowEmpty)
{
    cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsString(value) || !value->valuestring) return 0;
    size_t length = strlen(value->valuestring);
    if (length >= capacity || (!allowEmpty && length == 0)) return 0;
    memcpy(dest, value->valuestring, length + 1);
    return 1;
}

static int SameRequest(const StoredRequest *a, const StoredRequest *b)
{
    return a->method == b->method && strcmp(a->name,b->name)==0 &&
           strcmp(a->collection,b->collection)==0 && strcmp(a->url,b->url)==0 &&
           strcmp(a->body,b->body)==0 && strcmp(a->headers,b->headers)==0 &&
           strcmp(a->params,b->params)==0;
}

int Store_ExportJSON(const char *path)
{
    if (!path || !*path) return 0;
    cJSON *root = cJSON_CreateObject();
    if (!root) return 0;
    cJSON *groups = cJSON_AddArrayToObject(root, "collections");
    cJSON *requests = cJSON_AddArrayToObject(root, "requests");
    int ok = groups && requests &&
             cJSON_AddStringToObject(root, "format", "api-forge-collections") &&
             cJSON_AddNumberToObject(root, "version", 1);
    for (int i=0; ok && i<collectionCount; i++) {
        cJSON *name = cJSON_CreateString(collections[i]);
        if (!name) { ok=0; break; }
        cJSON_AddItemToArray(groups,name);
    }
    for (int i=0; ok && i<savedCount; i++) {
        const StoredRequest *r = &savedRequests[i];
        if (r->method < HTTP_METHOD_GET || r->method > HTTP_METHOD_DELETE) {ok=0;break;}
        cJSON *entry = cJSON_CreateObject();
        if (!entry) {ok=0;break;}
        cJSON_AddItemToArray(requests,entry);
        ok = cJSON_AddStringToObject(entry,"name",r->name) &&
             cJSON_AddStringToObject(entry,"collection",r->collection) &&
             cJSON_AddStringToObject(entry,"method",methodNames[r->method]) &&
             cJSON_AddStringToObject(entry,"url",r->url) &&
             cJSON_AddStringToObject(entry,"body",r->body) &&
             cJSON_AddStringToObject(entry,"headers",r->headers) &&
             cJSON_AddStringToObject(entry,"params",r->params);
    }
    char *json = ok ? cJSON_Print(root) : NULL;
    cJSON_Delete(root);
    if (!json) return 0;
    FILE *file = fopen(path,"wb");
    if (!file) {cJSON_free(json);return 0;}
    size_t length = strlen(json);
    ok = fwrite(json,1,length,file)==length;
    if (fclose(file)!=0) ok=0;
    cJSON_free(json);
    return ok;
}

int Store_ImportJSON(const char *path)
{
    if (!path || !*path) return 0;
    FILE *file = fopen(path,"rb");
    if (!file) return 0;
    /* Hard size cap prevents untrusted backup files exhausting memory. */
    if (fseek(file,0,SEEK_END)!=0) {fclose(file);return 0;}
    long size = ftell(file);
    if (size < 0 || size > 4L*1024L*1024L || fseek(file,0,SEEK_SET)!=0) {fclose(file);return 0;}
    char *buffer = malloc((size_t)size+1);
    if (!buffer) {fclose(file);return 0;}
    int ok = fread(buffer,1,(size_t)size,file)==(size_t)size;
    fclose(file);
    buffer[size]='\0';
    if (!ok || memchr(buffer,'\0',(size_t)size)) {free(buffer);return 0;}
    cJSON *root = cJSON_ParseWithLengthOpts(buffer,(size_t)size+1,NULL,1);
    free(buffer);
    if (!root) return 0;
    cJSON *format = cJSON_GetObjectItemCaseSensitive(root,"format");
    cJSON *version = cJSON_GetObjectItemCaseSensitive(root,"version");
    cJSON *groups = cJSON_GetObjectItemCaseSensitive(root,"collections");
    cJSON *requests = cJSON_GetObjectItemCaseSensitive(root,"requests");
    ok = cJSON_IsObject(root) && cJSON_IsString(format) &&
         strcmp(format->valuestring,"api-forge-collections")==0 &&
         cJSON_IsNumber(version) && version->valuedouble==1 &&
         cJSON_IsArray(groups) && cJSON_IsArray(requests) &&
         cJSON_GetArraySize(groups)<=COLLECTION_MAX && cJSON_GetArraySize(requests)<=STORE_MAX;
    StoredRequest *staged = ok ? calloc(STORE_MAX,sizeof(*staged)) : NULL;
    char (*stagedGroups)[STORE_NAME] = ok ? calloc(COLLECTION_MAX,STORE_NAME) : NULL;
    if (!staged || !stagedGroups) ok=0;
    int stagedCount = savedCount, stagedGroupCount = collectionCount;
    if (ok) {
        memcpy(staged,savedRequests,sizeof(savedRequests));
        memcpy(stagedGroups,collections,sizeof(collections));
    }
    for (int i=0; ok && i<cJSON_GetArraySize(groups); i++) {
        cJSON *item = cJSON_GetArrayItem(groups,i);
        if (!cJSON_IsString(item) || !item->valuestring || !item->valuestring[0] ||
            strlen(item->valuestring)>=STORE_NAME) {ok=0;break;}
        int found=0;
        for (int j=0;j<stagedGroupCount;j++)
            if (strcmp(stagedGroups[j],item->valuestring)==0) {found=1;break;}
        if (!found) {
            if (stagedGroupCount>=COLLECTION_MAX) {ok=0;break;}
            strcpy(stagedGroups[stagedGroupCount++],item->valuestring);
        }
    }
    for (int i=0; ok && i<cJSON_GetArraySize(requests); i++) {
        cJSON *entry = cJSON_GetArrayItem(requests,i);
        StoredRequest *r = calloc(1,sizeof(*r));
        if (!r) {ok=0;break;}
        char method[16];
        ok = cJSON_IsObject(entry) &&
             JsonString(entry,"name",r->name,sizeof(r->name),0) &&
             JsonString(entry,"collection",r->collection,sizeof(r->collection),1) &&
             JsonString(entry,"method",method,sizeof(method),0) &&
             JsonString(entry,"url",r->url,sizeof(r->url),0) &&
             JsonString(entry,"body",r->body,sizeof(r->body),1) &&
             JsonString(entry,"headers",r->headers,sizeof(r->headers),1) &&
             JsonString(entry,"params",r->params,sizeof(r->params),1);
        if (ok) {
            int foundMethod=0;
            for (int m=0;m<5;m++) if (strcmp(method,methodNames[m])==0) {r->method=(HttpMethod)m;foundMethod=1;break;}
            if (!foundMethod) ok=0;
        }
        if (ok && r->collection[0]) {
            int found=0;
            for (int j=0;j<stagedGroupCount;j++) if (strcmp(r->collection,stagedGroups[j])==0) {found=1;break;}
            if (!found) ok=0;
        }
        if (ok) {
            int found=0;
            for (int j=0;j<stagedCount;j++) if (SameRequest(r,&staged[j])) {found=1;break;}
            if (!found) {
                if (stagedCount>=STORE_MAX) ok=0;
                else staged[stagedCount++]=*r;
            }
        }
        free(r);
    }
    cJSON_Delete(root);
    if (ok && (stagedCount!=savedCount || stagedGroupCount!=collectionCount)) {
        StoredRequest *backup = malloc(sizeof(savedRequests));
        char (*backupGroups)[STORE_NAME] = malloc(sizeof(collections));
        if (!backup || !backupGroups) ok=0;
        else {
            memcpy(backup,savedRequests,sizeof(savedRequests));
            memcpy(backupGroups,collections,sizeof(collections));
            int oldCount=savedCount, oldGroupCount=collectionCount;
            memcpy(savedRequests,staged,sizeof(savedRequests));
            memcpy(collections,stagedGroups,sizeof(collections));
            savedCount=stagedCount; collectionCount=stagedGroupCount;
            if (!Store_Save()) {
                memcpy(savedRequests,backup,sizeof(savedRequests));
                memcpy(collections,backupGroups,sizeof(collections));
                savedCount=oldCount; collectionCount=oldGroupCount;
                ok=0;
            }
        }
        free(backup); free(backupGroups);
    }
    free(staged); free(stagedGroups);
    return ok;
}
