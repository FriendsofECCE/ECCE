# Writes OUT with the commit the tree is built from (#1317), so a test can
# tell an install made from this tree from a stale one.  "unknown" without
# git (a source tarball).  The file is rewritten only when it changes.
# safe.directory: a checkout owned by another user (a CI container runs as
# root on the runner's checkout) makes git refuse the repository otherwise.
execute_process(COMMAND git -c "safe.directory=${SRC}" -C "${SRC}" rev-parse HEAD
                OUTPUT_VARIABLE _id OUTPUT_STRIP_TRAILING_WHITESPACE
                RESULT_VARIABLE _rc ERROR_QUIET)
if(NOT _rc EQUAL 0 OR _id STREQUAL "")
  set(_id unknown)
endif()
set(_old "")
if(EXISTS "${OUT}")
  file(READ "${OUT}" _old)
endif()
if(NOT _old STREQUAL "${_id}\n")
  file(WRITE "${OUT}" "${_id}\n")
endif()
