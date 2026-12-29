// dlssg-to-xefg usa dxil-spirv solo cuando la GPU va por Vulkan. Aquí todo es D3D12: estas funciones no se llaman nunca.
#include <dxil_spirv_c.h>

#include <cstdlib>

extern "C" {
dxil_spv_result dxil_spv_parse_dxil_blob(const void*, size_t, dxil_spv_parsed_blob*) { std::abort(); }
dxil_spv_result dxil_spv_create_converter(dxil_spv_parsed_blob, dxil_spv_converter*) { std::abort(); }
dxil_spv_result dxil_spv_converter_add_option(dxil_spv_converter, const dxil_spv_option_base*) { std::abort(); }
dxil_spv_result dxil_spv_converter_run(dxil_spv_converter) { std::abort(); }
dxil_spv_result dxil_spv_converter_get_compiled_spirv(dxil_spv_converter, dxil_spv_compiled_spirv*) { std::abort(); }
void dxil_spv_converter_free(dxil_spv_converter) { std::abort(); }
void dxil_spv_parsed_blob_free(dxil_spv_parsed_blob) { std::abort(); }
void dxil_spv_converter_set_srv_remapper(dxil_spv_converter, dxil_spv_srv_remapper_cb, void*) { std::abort(); }
void dxil_spv_converter_set_uav_remapper(dxil_spv_converter, dxil_spv_uav_remapper_cb, void*) { std::abort(); }
void dxil_spv_converter_set_cbv_remapper(dxil_spv_converter, dxil_spv_cbv_remapper_cb, void*) { std::abort(); }
void dxil_spv_converter_set_sampler_remapper(dxil_spv_converter, dxil_spv_sampler_remapper_cb, void*) { std::abort(); }
void dxil_spv_converter_set_root_constant_word_count(dxil_spv_converter, unsigned) { std::abort(); }
void dxil_spv_set_thread_log_callback(dxil_spv_log_cb, void*) { std::abort(); }
}
