#ifndef RECVX_FILE_WRAPPERS_H
#define RECVX_FILE_WRAPPERS_H
#ifdef __cplusplus
extern "C"
{
#endif
    /* Host representation mirrors fields in upstream adxwrap.h; never serialized. */
    typedef struct AFS_PATINFO
    {
        char *AfsFileName;
        int PartitionId;
        int MaxInsideFileNum;
        unsigned char *pInfoWork;
    } AFS_PATINFO;
    int CreatePartitionEx(AFS_PATINFO *partitions);
    void recvx_reset_file_wrappers(void);
    typedef int (*RecvxFilePump)(void *context);
    void recvx_file_pump_set(RecvxFilePump pump, void *context);
    int recvx_mount_service_wait(int mode);
    void recvx_file_required_failure(const char *operation);
    /* Original adxwrap.c file-only functions compiled by the optional source subset.
     * Audio/mount/thread setup is NOT replaced by an invented InitAdx implementation. */
    int SearchAdxFSlot(void);
    int OpenAfsInsideFile(unsigned int partition, unsigned int file);
    int GetAfsInsideFileSize(int slot);
    void RequestReadAfsInsideFile(int slot, unsigned char *address);
    int CheckReadEndAfsInsideFile(int slot);
    void CloseAfsInsideFile(int slot);
    void StopAfsInsideFile(int slot);
    /* Single-thread host contract; defined in wrapper_runtime.c. */
    void ADXPS2_Lock(void);
    void ADXPS2_Unlock(void);
    void FlushCache(int mode);
#ifdef __cplusplus
}
#endif
#endif
