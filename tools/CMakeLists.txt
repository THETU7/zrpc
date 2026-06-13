add_executable(zrpc_cli zrpc_cli.cpp)
target_link_libraries(zrpc_cli PRIVATE zrpc::zrpc)

zrpc_set_project_warnings(zrpc_cli)
