struct VertexOutput {
    @builtin(position) pos: vec4f,
    @location(0) color: vec4f,
}

@vertex fn vertex(@builtin(vertex_index) i:u32) -> VertexOutput {
    var p = array(vec2f(-0.75,-0.75),vec2f(0.75,-0.75),vec2f(0.0,0.75));
    var color = vec4f(1,0,0,1);
    if i >= 6u { color = vec4f(1,0,0,0.5); }
    else if i >= 3u { color = vec4f(0,1,0,1); }
    return VertexOutput(vec4f(p[i%3u],select(0.25,0.75,i>=3u),1),color);
}
@fragment fn fragment(input:VertexOutput) -> @location(0) vec4f {
    return input.color;
}
