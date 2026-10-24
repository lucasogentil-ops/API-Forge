#include "request_store.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const char *path = "af030-roundtrip.json";
    const char *invalid = "af030-invalid.json";
    remove("api-forge-requests.dat");
    remove(path); remove(invalid);
    assert(Store_AddCollection("Development"));
    StoredRequest r = {0};
    strcpy(r.name, "Get Users");
    strcpy(r.collection, "Development");
    strcpy(r.url, "https://example.com/users");
    strcpy(r.headers, "Accept: application/json");
    strcpy(r.params, "page=1");
    r.method = HTTP_METHOD_GET;
    assert(Store_Add(&r));
    assert(Store_ExportJSON(path));
    savedCount = 0; collectionCount = 0;
    assert(Store_ImportJSON(path));
    assert(savedCount == 1 && collectionCount == 1);
    assert(strcmp(savedRequests[0].params,"page=1")==0);
    assert(Store_ImportJSON(path));
    assert(savedCount == 1 && collectionCount == 1);
    FILE *f = fopen(invalid,"wb"); assert(f);
    fputs("{not valid JSON",f); fclose(f);
    assert(!Store_ImportJSON(invalid));
    assert(savedCount == 1 && collectionCount == 1);
    remove(path); remove(invalid); remove("api-forge-requests.dat");
    puts("AF-030 round-trip, deduplication and invalid JSON passed");
    return 0;
}
