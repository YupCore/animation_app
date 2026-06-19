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
uniform mat3 app_layerToComposition;
uniform mat3 app_compositionToLayer;
uniform mat3 app_layerToSource;
uniform mat3 app_sourceToLayer;

vec2 app_transform_point(mat3 transform, vec2 point) {
    return (transform * vec3(point, 1.0)).xy;
}

vec2 app_output_pixel_coord() {
    return app_uv * app_outputResolution;
}

vec2 app_input_pixel_coord() {
    return app_uv * app_inputResolution;
}

vec2 app_layer_pixel_coord() {
    return app_uv * app_layerResolution;
}

vec2 app_layer_pixel_from_output_pixel(vec2 output_pixel) {
    return output_pixel * (app_layerResolution * app_outputTexelSize);
}

vec2 app_output_pixel_from_layer_pixel(vec2 layer_pixel) {
    return layer_pixel * (app_outputResolution * app_layerTexelSize);
}

vec2 app_layer_to_composition_pixel(vec2 layer_pixel) {
    return app_transform_point(app_layerToComposition, layer_pixel);
}

vec2 app_composition_to_layer_pixel(vec2 composition_pixel) {
    return app_transform_point(app_compositionToLayer, composition_pixel);
}

vec2 app_composition_pixel_from_output_pixel(vec2 output_pixel) {
    return app_layer_to_composition_pixel(app_layer_pixel_from_output_pixel(output_pixel));
}

vec2 app_output_pixel_from_composition_pixel(vec2 composition_pixel) {
    return app_output_pixel_from_layer_pixel(
        app_composition_to_layer_pixel(composition_pixel));
}

vec2 app_layer_to_source_pixel(vec2 layer_pixel) {
    return app_transform_point(app_layerToSource, layer_pixel);
}

vec2 app_source_to_layer_pixel(vec2 source_pixel) {
    return app_transform_point(app_sourceToLayer, source_pixel);
}

vec2 app_source_pixel_coord() {
    return app_layer_to_source_pixel(app_layer_pixel_coord());
}

vec2 app_source_uv_from_source_pixel(vec2 source_pixel) {
    return (source_pixel + vec2(0.5)) * app_sourceTextureTexelSize;
}

vec2 app_source_uv_from_layer_pixel(vec2 layer_pixel) {
    return app_source_uv_from_source_pixel(app_layer_to_source_pixel(layer_pixel));
}
