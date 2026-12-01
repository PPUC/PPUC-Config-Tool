add_executable(ppuc-config main.cpp)
target_link_libraries(ppuc-config PRIVATE ppuc_config_core)
ppuc_config_enable_warnings(ppuc-config)
