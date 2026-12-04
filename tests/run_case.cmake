# Lance xidemo et vérifie le code de retour + des motifs (regex) dans la sortie.
# Variables : EXE, SCHEMA, INPUT, EXPECT_EXIT,
#             EXTRA (options supplémentaires) et EXPECT (motifs), séparés par "@@"

string(REPLACE "@@" ";" extra "${EXTRA}")

execute_process(
    COMMAND "${EXE}" ${extra} --schema "${SCHEMA}" "${INPUT}"
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)

set(all "${out}${err}")
message("${all}")

if(NOT rc EQUAL EXPECT_EXIT)
    message(FATAL_ERROR "code de retour ${rc}, attendu ${EXPECT_EXIT}")
endif()

string(REPLACE "@@" ";" patterns "${EXPECT}")
foreach(p IN LISTS patterns)
    if(NOT all MATCHES "${p}")
        message(FATAL_ERROR "motif introuvable dans la sortie : ${p}")
    endif()
endforeach()
