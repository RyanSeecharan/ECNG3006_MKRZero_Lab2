/*
ECNG 3006
Name: Ryan Seecharan
ID No: 816033870
*/

/* C-language application entry point */
extern "C" void app_start(void);

/* Arduino framework entry points */
extern "C" void setup(void)
{
    app_start();
}

extern "C" void loop(void)
{
    /* FreeRTOS controls task execution. */
}
