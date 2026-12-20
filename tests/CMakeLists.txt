add_executable(test_codec test_codec.c)
target_link_libraries(test_codec PRIVATE z21)
add_test(NAME codec COMMAND test_codec)

# Test end-to-end del client contro una finta Z21 su localhost (solo POSIX).
if(NOT WIN32)
    add_executable(test_client_loopback test_client_loopback.c)
    target_link_libraries(test_client_loopback PRIVATE z21)
    add_test(NAME client_loopback COMMAND test_client_loopback)
endif()
