# In-process test of the engine's modal dialogs while the transfer window closes.
# Same engine source set as engine_api_test, only the driver differs. See cases/modal_close.py.
include(engine_api_test.pro)
TARGET   = modal_close_test
SOURCES -= $$PWD/engine_api_test.cpp
SOURCES += $$PWD/modal_close_test.cpp
