// Puts world, picture of the game and our own windows together on the output. build.ps1 translates each function that presenter.cpp names as screen_code::...
// Each picture pixel keeps a flat centre and blends only over the width of one output pixel at its border. That looks
// sharp at uneven factors such as 3.125 without pixels of visibly different size.
cbuffer Constants : register(b0) {
    float2 origin, extent, size; float scale, hasWorld;
    float2 worldSize, worldOrigin; float zoom, hasHd, hdInterface, rawWorld;
    float rawTop, hasSoft; float2 blurStep;
    float4 page;
};
Texture2D picture : register(t0);
Texture2D world : register(t1);
Texture2D hdPicture : register(t2);
Texture2D brightness : register(t3);
Texture2D interfaceHd : register(t4);
Texture2D soft : register(t5);
SamplerState smooth : register(s0);
struct Varying { float4 position : SV_Position; float2 pixel : TEXCOORD; };
Varying vertexMain(uint id : SV_VertexID) {
    float2 corner = float2((id << 1) & 2, id & 2);
    Varying v;
    v.position = float4(corner * float2(2, -2) + float2(-1, 1), 0, 1);
    v.pixel = origin + corner * extent;
    return v;
}
float4 sharp(Texture2D image, float2 pixel, float2 imageSize, float factor) {
    if (any(pixel < 0) || any(pixel >= imageSize)) return float4(0, 0, 0, 1);
    float2 base = floor(pixel - 0.5) + 0.5;
    float2 blend = saturate((pixel - base - 0.5) * max(factor, 1) + 0.5);
    return image.Sample(smooth, (base + blend) / imageSize);
}
// The brightness set in the game. The window of the renderer does not get it.
float3 brightened(float3 c) {
    int3 at = saturate(c) * 255 + 0.5;
    return float3(brightness.Load(int3(at.r, 0, 0)).r, brightness.Load(int3(at.g, 0, 0)).g, brightness.Load(int3(at.b, 0, 0)).b);
}
// The interface was drawn on black (t0) and on white (t1). The difference says how open a pixel is. Green has the finest steps.
float4 unpackMain(float4 position : SV_Position) : SV_Target {
    int3 at = int3(position.xy, 0);
    float3 colour = picture.Load(at).rgb;
    return float4(colour, hasWorld == 0 ? 1 : 1 - saturate(world.Load(at).g - colour.g));
}
// The page once more in small. Four by four samples between the pixels cover all of them.
float4 shrinkMain(Varying v) : SV_Target {
    float3 sum = 0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) sum += picture.SampleLevel(smooth, (v.pixel + (float2(x, y) - 1.5) / 4 * page.zw * blurStep) / size, 0).rgb;
    return float4(sum / 16, 1);
}
float4 blurMain(Varying v) : SV_Target {
    float3 sum = 0;
    float weights = 0;
    for (int i = -12; i <= 12; ++i) {
        float weight = exp(-i * i / 50.0);
        sum += picture.SampleLevel(smooth, v.pixel / size + i * blurStep, 0).rgb * weight;
        weights += weight;
    }
    return float4(sum / weights, 1);
}
// Beside the page: its mirror image, blurred, and darker towards the border of the screen. The noise hides the steps of dark colours.
float3 beside(float2 pixel, float2 position) {
    float2 at = (pixel - page.xy) / page.zw;
    float2 outside = max(-at, at - 1);
    float away = max(outside.x, outside.y);
    if (hasSoft == 0 || away <= 0) return 0;
    float3 c = soft.SampleLevel(smooth, 1 - abs(1 - abs(at)), 0).rgb * lerp(0.5, 0.2, saturate(away * 5));
    float noise = frac(52.9829189 * frac(dot(position, float2(0.06711056, 0.00583715))));
    return brightened(c) + (noise - 0.5) / 255;
}
// Catmull-Rom between the pixels of a video. Nine samples, two weights at a time come from the filter of the graphics card.
float enlarged(Texture2D image, float2 pixel, float2 imageSize) {
    float2 middle = floor(pixel - 0.5) + 0.5, t = pixel - middle;
    float2 w0 = t * (-0.5 + t * (1 - 0.5 * t)), w1 = 1 + t * t * (-2.5 + 1.5 * t), w2 = t * (0.5 + t * (2 - 1.5 * t)), w3 = t * t * (-0.5 + 0.5 * t);
    float2 places[3] = {middle - 1, middle + w2 / (w1 + w2), middle + 2}, weights[3] = {w0, w1 + w2, w3};
    float sum = 0;
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x) sum += image.SampleLevel(smooth, float2(places[x].x, places[y].y) / imageSize, 0).r * weights[x].x * weights[y].y;
    return sum;
}
// A video. t0: brightness, t1: red difference, t2: blue difference
float4 videoMain(Varying v) : SV_Target {
    if (any(v.pixel < 0) || any(v.pixel >= size)) return float4(0, 0, 0, 1);
    float y = 0;
    if (scale > 0.99) y = enlarged(picture, v.pixel, size);     // exactly the pixels of the video if it is as large as the monitor
    else for (int i = 0; i < 4; ++i) y += picture.SampleLevel(smooth, (v.pixel + (float2(i & 1, i >> 1) - 0.5) / (2 * scale)) / size, 0).r / 4;
    float r = world.SampleLevel(smooth, v.pixel / size, 0).r - 128 / 255.0, b = hdPicture.SampleLevel(smooth, v.pixel / size, 0).r - 128 / 255.0;
    y = 1.164 * (y - 16 / 255.0);
    return float4(brightened(float3(y + 1.596 * r, y - 0.813 * r - 0.392 * b, y + 2.017 * b)), 1);
}
float4 pixelMain(Varying v) : SV_Target {
    float4 top = sharp(picture, v.pixel, size, scale);
    if (rawTop != 0 && all(v.pixel >= 0) && all(v.pixel < size)) top.rgb = brightened(top.rgb);     // borders stay black
    if (hdInterface != 0 && all(v.pixel >= 0) && all(v.pixel < size)) {
        float4 hd = interfaceHd.Load(int3(v.position.xy, 0));
        hd.rgb = brightened(hd.rgb);
        // Without a world below, soft outlines show the original.
        top = hasWorld == 0 ? float4(hd.rgb + top.rgb * (1 - hd.a), 1) : hd;
    }
    // What the game draws beside the page lies on black, which counts as empty.
    if (hasWorld == 0) return float4(top.rgb + beside(v.pixel, v.position.xy) * (1 - saturate(4 * max(top.r, max(top.g, top.b)))), 1);
    float2 place = (v.pixel - size / 2) / zoom + worldOrigin;
    float3 below = 0;
    if (hasHd == 0) below = sharp(world, place, worldSize, scale * zoom).rgb;
    else if (all(place >= 0) && all(place < worldSize)) below = hdPicture.Load(int3(v.position.xy, 0)).rgb;
    if (rawWorld != 0) below = brightened(below);   // with HD always, except for hd_view
    return float4(top.rgb + below * (1 - top.a), 1);
}
