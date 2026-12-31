# Stop/skip while the transfer thread creates the destination folder. See cases/mkpath_stop.py.
# CONFIG+=uring links the pipelined io_uring TransferThread instead of the async one.
uring: include(engine_api_uring_test.pro)
else:  include(engine_api_test.pro)
TARGET   = mkpath_stop_test
SOURCES -= $$PWD/engine_api_test.cpp
SOURCES += $$PWD/mkpath_stop_test.cpp
