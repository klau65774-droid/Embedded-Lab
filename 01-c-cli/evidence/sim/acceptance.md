# P01 PC acceptance

2026-12-18T13:18:06+08:00

|Case|Run|Exit|Lines|Result|
|---|---:|---:|---:|---|
|T01|1|0|3|PASS|
|T02|1|0|5|PASS|
|T03|1|0|3|PASS|
|T04|1|0|4|PASS|
|T04|2|0|6|PASS|
|T05|1|0|4|PASS|
|T05|2|0|4|PASS|
|T06|1|0|6|PASS|
|T06|2|0|4|PASS|
|T07|1|0|5|PASS|
|T07|2|0|6|PASS|
|T08|1|0|1|PASS|
|T09|1|0|3|PASS|
|T09|2|0|5|PASS|
|T09|3|0|1|PASS|
|T09|4|0|1|PASS|
|T10|1|0|4|PASS|
|T10|2|0|7|PASS|
|T11|1|0|1|PASS|
|T11|2|0|0|PASS|
|T11|3|0|1|PASS|
|T11|4|0|0|PASS|
|T12|1|0|100|PASS|

12/12 PASS, 23 processes

## T01 / 1

~~~text
input    b'HELP\nVERSION\nSTATUS\n'
expected b'OK HELP VERSION STATUS LED GET SET RESET\nOK VERSION 1.0.0\nOK LED=OFF INTERVAL=2000\n'
actual   b'OK HELP VERSION STATUS LED GET SET RESET\nOK VERSION 1.0.0\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T02 / 1

~~~text
input    b'LED ON\nLED ON\nGET LED\nLED OFF\nLED OFF\n'
expected b'OK LED=ON\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\n'
actual   b'OK LED=ON\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\n'
stderr   b''
~~~

## T03 / 1

~~~text
input    b'LED TOGGLE\nLED TOGGLE\nSTATUS\n'
expected b'OK LED=ON\nOK LED=OFF\nOK LED=OFF INTERVAL=2000\n'
actual   b'OK LED=ON\nOK LED=OFF\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T04 / 1

~~~text
input    b'SET INTERVAL 100\nSET INTERVAL 60000\nSET INTERVAL 000500\nGET INTERVAL\n'
expected b'OK INTERVAL=100\nOK INTERVAL=60000\nOK INTERVAL=500\nOK INTERVAL=500\n'
actual   b'OK INTERVAL=100\nOK INTERVAL=60000\nOK INTERVAL=500\nOK INTERVAL=500\n'
stderr   b''
~~~

## T04 / 2

~~~text
input    b'LED ON\nSET INTERVAL 00000000000000000000000000000000000000000000000500\nSTATUS\nRESET\nGET INTERVAL\nSTATUS\n'
expected b'OK LED=ON\nOK INTERVAL=500\nOK LED=ON INTERVAL=500\nOK RESET\nOK INTERVAL=2000\nOK LED=OFF INTERVAL=2000\n'
actual   b'OK LED=ON\nOK INTERVAL=500\nOK LED=ON INTERVAL=500\nOK RESET\nOK INTERVAL=2000\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T05 / 1

~~~text
input    b'SET INTERVAL 99\nSET INTERVAL 60001\nSET INTERVAL 999999999999999999999999999999\nGET INTERVAL\n'
expected b'ERR RANGE\nERR RANGE\nERR RANGE\nOK INTERVAL=2000\n'
actual   b'ERR RANGE\nERR RANGE\nERR RANGE\nOK INTERVAL=2000\n'
stderr   b''
~~~

## T05 / 2

~~~text
input    b'SET INTERVAL 0\nSET INTERVAL 4294967796\nSET INTERVAL 18446744073709552116\nSTATUS\n'
expected b'ERR RANGE\nERR RANGE\nERR RANGE\nOK LED=OFF INTERVAL=2000\n'
actual   b'ERR RANGE\nERR RANGE\nERR RANGE\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T06 / 1

~~~text
input    b'SET INTERVAL -1\nSET INTERVAL +100\nSET INTERVAL 1.5\nSET INTERVAL 123abc\nSET INTERVAL 0x100\nSTATUS\n'
expected b'ERR ARG\nERR ARG\nERR ARG\nERR ARG\nERR ARG\nOK LED=OFF INTERVAL=2000\n'
actual   b'ERR ARG\nERR ARG\nERR ARG\nERR ARG\nERR ARG\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T06 / 2

~~~text
input    b'LED ON\nSET INTERVAL 500\nSET INTERVAL 9999999999999abc\nSTATUS\n'
expected b'OK LED=ON\nOK INTERVAL=500\nERR ARG\nOK LED=ON INTERVAL=500\n'
actual   b'OK LED=ON\nOK INTERVAL=500\nERR ARG\nOK LED=ON INTERVAL=500\n'
stderr   b''
~~~

## T07 / 1

~~~text
input    b'led on\nLED\nLED BAD\nSTATUS X\nSET INTERVAL\n'
expected b'ERR CMD\nERR ARG\nERR ARG\nERR ARG\nERR ARG\n'
actual   b'ERR CMD\nERR ARG\nERR ARG\nERR ARG\nERR ARG\n'
stderr   b''
~~~

## T07 / 2

~~~text
input    b'GET TEMP\nLED ON X\nSET INTERVAL 500 X\nRESET X\nEXIT X\nSTATUS\n'
expected b'ERR ARG\nERR ARG\nERR ARG\nERR ARG\nERR ARG\nOK LED=OFF INTERVAL=2000\n'
actual   b'ERR ARG\nERR ARG\nERR ARG\nERR ARG\nERR ARG\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T08 / 1

~~~text
input    b'\n\r\n   \n   LED   ON   \r\n'
expected b'OK LED=ON\n'
actual   b'OK LED=ON\n'
stderr   b''
~~~

## T09 / 1

~~~text
input    b'STATUS                                                         \nSTATUS                                                          \nSTATUS\n'
expected b'OK LED=OFF INTERVAL=2000\nERR LONG\nOK LED=OFF INTERVAL=2000\n'
actual   b'OK LED=OFF INTERVAL=2000\nERR LONG\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T09 / 2

~~~text
input    b'STATUS                                                         \r\n                                                               \r\n                                                                \n\x00xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\r\nLED ONxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\nSTATUS\n'
expected b'OK LED=OFF INTERVAL=2000\nERR LONG\nERR LONG\nERR LONG\nOK LED=OFF INTERVAL=2000\n'
actual   b'OK LED=OFF INTERVAL=2000\nERR LONG\nERR LONG\nERR LONG\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T09 / 3

~~~text
input    b'XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX\rA\n'
expected b'ERR LONG\n'
actual   b'ERR LONG\n'
stderr   b''
~~~

## T09 / 4

~~~text
input    b'XXXX\tXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX\n'
expected b'ERR LONG\n'
actual   b'ERR LONG\n'
stderr   b''
~~~

## T10 / 1

~~~text
input    b'LED \x00ON\nLED \tON\nLED \rON\nGET LED\n'
expected b'ERR CHAR\nERR CHAR\nERR CHAR\nOK LED=OFF\n'
actual   b'ERR CHAR\nERR CHAR\nERR CHAR\nOK LED=OFF\n'
stderr   b''
~~~

## T10 / 2

~~~text
input    b'LED ON\x1a\n\x7f\n\x80\n\xff\n\r\r\nLED ON\x00\t\rX\nSTATUS\n'
expected b'ERR CHAR\nERR CHAR\nERR CHAR\nERR CHAR\nERR CHAR\nERR CHAR\nOK LED=OFF INTERVAL=2000\n'
actual   b'ERR CHAR\nERR CHAR\nERR CHAR\nERR CHAR\nERR CHAR\nERR CHAR\nOK LED=OFF INTERVAL=2000\n'
stderr   b''
~~~

## T11 / 1

~~~text
input    b'EXIT\n'
expected b'OK BYE\n'
actual   b'OK BYE\n'
stderr   b''
~~~

## T11 / 2

~~~text
input    b'LED ON'
expected b''
actual   b''
stderr   b''
~~~

## T11 / 3

~~~text
input    b'EXIT\nSTATUS\n'
expected b'OK BYE\n'
actual   b'OK BYE\n'
stderr   b''
~~~

## T11 / 4

~~~text
input    b'\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\r'
expected b''
actual   b''
stderr   b''
~~~

## T12 / 1

~~~text
input    b'LED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\nLED TOGGLE\nGET LED\n'
expected b'OK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\n'
actual   b'OK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\nOK LED=ON\nOK LED=ON\nOK LED=OFF\nOK LED=OFF\n'
stderr   b''
~~~
