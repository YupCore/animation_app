#define app_uv fragmentUv
#define app_outColor FragColor

uniform vec2 app_inputResolution;
uniform vec2 app_inputTexelSize;
uniform vec2 app_outputResolution;
uniform vec2 app_outputTexelSize;

vec2 app_output_pixel_coord() {
    return app_uv * app_outputResolution;
}

vec2 app_input_pixel_coord() {
    return app_uv * app_inputResolution;
}
