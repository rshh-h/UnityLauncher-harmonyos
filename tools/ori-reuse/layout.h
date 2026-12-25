// No Windows player is mapped. Poco uses this empty slot to number DLL imports.
#define UNITY_ENTRY 0
#define UNITY_FILE_SIZE 0
#define UNITY_TLS_START ((uintptr_t)tls_data)
#define UNITY_TLS_END UNITY_TLS_START
