#include "request_store.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
StoredRequest savedRequests[STORE_MAX]; int savedCount;
char collections[COLLECTION_MAX][STORE_NAME]; int collectionCount;
HistoryEntry history[HISTORY_MAX]; int historyCount;
/* Versioned fixed-size local file; never read untrusted lengths. */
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

/* Rename the collection and all requests assigned to it. Roll back on save failure. */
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

/* Delete only the collection; saved requests become ungrouped. */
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

/* Rename/delete a single saved request, restoring state if persistence fails. */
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
