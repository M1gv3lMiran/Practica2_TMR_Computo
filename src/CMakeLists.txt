#aqui lo que hacemos es guardar dentro de app_sources una lista de los archivos que se encuentran en src
FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*) 
# ahora registramos el codigo de los archivos que hemos guardado en app_sources como un componentes de ESP-IDF
idf_component_register(SRCS ${app_sources}
                       EMBED_TXTFILES ${CMAKE_SOURCE_DIR}/web/index.html)
# en la ultima linea lo que hacemos es meter el contenido del html como texto dentro del binario ya que como
# el ESP-32 no tiene disco el html tiene que viajar dentro del firmware  para servirlo desde la memoria del ESP-32.