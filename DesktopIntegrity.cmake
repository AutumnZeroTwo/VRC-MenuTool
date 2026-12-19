# The workspace can inherit a Low label. An explicit Medium label also caps
# a High desktop launcher, blocking background input and tray registration.
# Match the build session ceiling without requesting elevation at runtime.
set(icacls "$ENV{SystemRoot}/System32/icacls.exe")
execute_process(COMMAND "${icacls}" "${PROGRAM}" OUTPUT_VARIABLE labels
                COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "$ENV{SystemRoot}/System32/whoami.exe" /groups
                OUTPUT_VARIABLE groups COMMAND_ERROR_IS_FATAL ANY)
set(level M)
if(groups MATCHES "S-1-16-12288")
    set(level H)
endif()
if(labels MATCHES "(Low Mandatory Level|S-1-16-4096):[(]I[)]"
   OR (level STREQUAL "H" AND labels MATCHES "(Medium Mandatory Level|S-1-16-8192):[(]NW[)]"))
    execute_process(COMMAND "${icacls}" "${PROGRAM}" /setintegritylevel "${level}"
                    COMMAND_ERROR_IS_FATAL ANY)
endif()
