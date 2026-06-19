#define app_uv fragmentUv
#define app_outColor FragColor

uniform vec2 app_inputResolution;
uniform vec2 app_inputTexelSize;
uniform vec2 app_outputResolution;
uniform vec2 app_outputTexelSize;
uniform vec2 app_compositionResolution;
uniform vec2 app_compositionTexelSize;
uniform vec2 app_layerResolution;
uniform vec2 app_layerTexelSize;
uniform vec2 app_sourceTextureResolution;
uniform vec2 app_sourceTextureTexelSize;
uniform vec2 app_sourceOrigin;
uniform vec4 app_sourceFullRect;
uniform vec4 app_sourceVisibleRect;
uniform vec4 app_sourceSampleRect;
uniform vec4 app_sourceClipRect;

vec2 app_output_pixel_coord() {
    return app_uv * app_outputResolution;
}

vec2 app_input_pixel_coord() {
    return app_uv * app_inputResolution;
}

vec2 app_layer_pixel_coord() {
    return app_uv * app_layerResolution;
}

vec2 app_source_pixel_coord() {
    return app_sourceOrigin + (app_uv * app_sourceTextureResolution);
}

vec2 app_source_uv_from_layer_pixel(vec2 layer_pixel) {
    return (layer_pixel - app_sourceOrigin + vec2(0.5)) * app_sourceTextureTexelSize;
}
