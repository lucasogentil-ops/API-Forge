
#include "app.h"

int main(void)
{
    AppState app = {0};

    App_Init(&app);

    while (!WindowShouldClose())
    {
        App_Update(&app);
        App_Draw(&app);
    }

    App_Shutdown();

    return 0;
}
