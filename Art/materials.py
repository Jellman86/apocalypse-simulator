"""Generate the simulator's materials in an Unreal Editor Python commandlet."""

import os

import unreal as u

lib = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
# Without this Unreal recompiles the whole material after every property change.
QUIET = u.PropertyAccessChangeNotifyMode.NEVER
# Names joined with +, to leave the others as they are. All of them by default.
WANTED = [name for name in os.environ.get("IMPACT_MATERIALS", "").split("+") if name]


def material(name, **properties):
    path = "/Game/Materials/" + name
    if WANTED and name not in WANTED:
        return u.new_object(u.Material)  # put together all the same, but never saved
    # Always a new asset. Unreal finds compiled shaders by an ID that belongs to the asset, so new code in an old
    # asset would keep showing the old shader from the cache.
    if assets.does_asset_exist(path):
        assert assets.delete_asset(path), path
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset(
        name, "/Game/Materials", u.Material, u.MaterialFactoryNew()
    )
    assert mat, path
    for key, value in properties.items():
        mat.set_editor_property(key, value, QUIET)
    return mat


def node(mat, name, **properties):
    result = lib.create_material_expression(
        mat, getattr(u, "MaterialExpression" + name), -600, 0
    )
    for key, value in properties.items():
        result.set_editor_property(key, value, QUIET)
    return result


def custom(mat, code, inputs, output=u.CustomMaterialOutputType.CMOT_FLOAT4, extra=()):
    result = node(mat, "Custom", code=code, output_type=output)
    pins = []
    for name in inputs:
        pin = u.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    result.set_editor_property("inputs", pins, QUIET)
    if extra:
        outs = []
        for name, kind in extra:
            out = u.CustomOutput()
            out.set_editor_property("output_name", name)
            out.set_editor_property("output_type", kind)
            outs.append(out)
        # No QUIET: UMaterialExpressionCustom::PostEditChangeProperty must call RebuildOutputs().
        result.set_editor_property("additional_outputs", outs)
    for name, (source, source_pin) in inputs.items():
        assert lib.connect_material_expressions(source, source_pin, result, name), name
    return result


def output(source, pin, prop):
    assert lib.connect_material_property(
        source, pin, getattr(u.MaterialProperty, "MP_" + prop)
    ), prop


def mask(mat, source, channels):
    result = node(mat, "ComponentMask", **{c: c in channels for c in "rgba"})
    assert lib.connect_material_expressions(source, "", result, "")
    return result


def finish(mat):
    # Not compiled here: the first run compiles only the variants it needs, which is far quicker. Run
    # "Tools/unreal.sh shots" afterwards to catch shader errors.
    if mat.get_path_name().startswith("/Game/"):
        assert assets.save_loaded_asset(mat, False)


def vector(mat, name):
    return node(mat, "VectorParameter", parameter_name=name, default_value=u.LinearColor(0, 0, 0, 0))


# Ground: noise at every scale from metres to continents, crater and damage colouring, and thin rings for
# the moving fronts. All distances arrive in metres from the simulation.
#   Fronts = blast front, seismic front, observer distance, transient crater diameter
#   Zones  = wood buildings collapse, windows break, foliage burnt, clouds shown (0 or 1)
#   Blast  = an asteroid's blast by direction, from ahead (+X) round to behind, and distance. The logarithm of its
#            overpressure in pascals, and by how many seconds it lags behind sound along the ground. From UImpactBlast
#   Since  = whether to use that rather than Fronts.x and circles (0 or 1), seconds since the burst or impact, length of the blast wave
#   Look   = borders shown (0 or 1), debris front, how far out the air has become too warm for clouds, directions in Buried
#   Buried = by direction and distance, the share of the ground that simulated debris hides, on land and at sea
#   Melt   = temperature inside the molten rock on the crater floor, seconds since the impact, nothing, and its radius
#   East, North, Up = Earth's axes seen from the impact site, for looking up the map
#   Near0 to Near3 = satellite pictures 24, 96, 384 and 1536 km wide around one place, from UImpactImagery
#   Sharp  = how much of each picture to show
#   Waves  = height of the sea above its normal level in metres, over the whole world, from UImpactOcean
#   Crest  = when the first wave from the crater comes, in seconds or -1, and its height in metres, where that wave
#            is estimated because it is too narrow for the grid
#   Tide   = waves shown (0 or 1), how long that wave lasts in seconds or 0 if there is none, seconds since the impact
#   SharpAt, SharpEast, SharpNorth = that place in metres, and the pictures' axes, as seen in the scene
#   Paint  = how the map is coloured by one quantity: 0 = not at all, 1 = Field goes by direction and distance from
#            ground zero, 2 = by distance east and north of one place, 3 = by longitude and latitude,
#            4 = like 2, but Field is a picture of the people in their own colours; then how many
#            directions, or half the width in metres; then the number of stops on the scale; then how many distances
#   Field  = where each place is on the scale, from 0 to 1, and whether it has a value at all. From UImpactOverlay. For a tsunami the
#            second number has 4 more for sea beside a coast where people start to die, and 8 more where most do. For the chance of dying
#            it has 4 more where that jumps
#   Ramp   = the colours of that scale, as they are on the screen
#   Danger = where on the scale people start to die and where most do, and the same again for what also kills at its other end.
#            Below -5 where there is none
#   Lights = the lights of towns at night, and Sun = towards the sun, and how dark it is by day. From 1 to 2 the lights go out as well
#   SheetUp, SheetEast, SheetNorth = that place and its axes, as seen in the scene
#   Dusty  = what covers the ground is ash, which is paler than broken rock (0 or 1); it is snow, and ice at sea, and Buried goes by
#            longitude and latitude (0 or 1)
#            Its third number is how much of the turning of the Earth is lost (1 less the square of its speed against today's), and
#            above 0 Buried is by longitude and latitude too: when the sea comes to land and when it leaves its floor, on the same
#            scale, how high the ground lies and how far the sea rises in the end, in kilometres. With the fourth at 1 it is all sea.
#            With 2 more, Waves is by longitude and latitude and says how high the sea stands at this moment, in kilometres
#            With yet 2 more it is a tide: the first number of Buried is then where there is sea today, and lakes stay as they are
#   Eclipse = where the Moon is from the middle of the Earth, and how large it is, in radii of the Earth. 0 if it throws no shadow
#   Drift  = how far the air has run round the Earth ahead of the ground, in radians
#   Street = whether the viewer stands in a town (0 or 1), and how bright the ground is there on average by the light of its lamps
#   Mist, MistSize, MistLean, MistSun = Matter, Size, Lean and SunDirection of the mushroom cloud at ground zero, for its
#            shadow. See M_Cloud. The third number of MistLean is how far along X it stands, the last is how much of the cloud there is (0 to 1), and that of
#            MistSun is the power of the distance from the axis, the third of Turn there
NOISE = """
struct Noise {
 float hash(float3 p) {
  p=frac(p*.1031);
  p+=dot(p,p.zyx+31.32);
  return frac((p.x+p.y)*p.z);
 }
 float at(float3 p) {
  float3 i=floor(p), f=frac(p);
  f=f*f*(3.-2.*f);
  float2 o=float2(0,1);
  return lerp(lerp(lerp(hash(i),hash(i+o.yxx),f.x),lerp(hash(i+o.xyx),hash(i+o.yyx),f.x),f.y),
              lerp(lerp(hash(i+o.xxy),hash(i+o.yxy),f.x),lerp(hash(i+o.xyy),hash(i+o.yyy),f.x),f.y),f.z);
 }
 float ring(float r,float at,float width,float pixel) {
  float w=max(width,pixel*1.3);
  return at>0. ? 1.-smoothstep(w*.5,w*.5+pixel*1.2,abs(r-at)) : 0.;
 }
 // A blast: the pressure jumps at its front and falls back to normal within the length of the wave, as (1-t)exp(-t) after Friedlander.
 // From far away only its front is left to be seen. Air under pressure is hardly to be seen at all, so the light of it is drawn.
 float wave(float r,float at,float length,float pixel) {
  float wide=saturate(length/(pixel*14.)-.5), t=(at-r)/max(length,1.);
  return ring(r,at,pixel*2.,pixel)*lerp(1.2,.5,wide)+(at>0. && t>0. && t<1. ? .34*wide*(1.-t)*exp(-t) : 0.);
 }
};
Noise n;
"""
# SeaColour() in ImpactText.h draws the key to these colours, so change both together.
SEA = """
struct Sea {
 // 0 at 10 cm, 1 at 300 m and more, a third for every factor of ten or so. Negative below the normal level.
 float strength(float metres) { return sign(metres)*saturate(log10(max(abs(metres),.1)/.1)/3.48); }
 float3 colour(float s) {
  return s<0. ? lerp(float3(.01,.10,.34),float3(.015,.01,.07),-s)
              : lerp(lerp(float3(.02,.30,.42),float3(.20,.85,.80),saturate(s*2.)),float3(1.,1.,.94),saturate(s*2.-1.));
 }
 // Between the four nearest cells of a table. By hand, because a sampler only knows 256 steps from one cell to the next, and
 // lines of equal value would become as wide as such a step. `around`: the last column meets the first.
 float2 between(Texture2D<float4> t, float2 uv, bool around) {
  uint w,h;
  t.GetDimensions(w,h);
  float2 at=uv*float2(w,h)-.5, f=frac(at), sum=0.;
  int2 low=int2(floor(at)), size=int2(w,h);
  for(int k=0;k<4;k++) {
   int2 c=low+int2(k&1,k>>1);
   c.x=around ? (c.x+size.x)%size.x : clamp(c.x,0,size.x-1);
   float2 v=t.Load(int3(c.x,clamp(c.y,0,size.y-1),0)).rg;
   sum+=float2(v.x,fmod(v.y,4.))*((k&1) ? f.x : 1.-f.x)*((k>>1) ? f.y : 1.-f.y);
  }
  return sum;
 }
 // What the coasts there have come through, or whether the value jumps there: the fours in the second number, of the worst of the four nearest cells.
 float ashore(Texture2D<float4> t, float2 uv) {
  uint w,h;
  t.GetDimensions(w,h);
  int2 low=int2(floor(uv*float2(w,h)-.5)), size=int2(w,h);
  float worst=0.;
  for(int k=0;k<4;k++) {
   int2 c=low+int2(k&1,k>>1);
   worst=max(worst,floor(t.Load(int3((c.x+size.x)%size.x,clamp(c.y,0,size.y-1),0)).g/4.));
  }
  return worst;
 }
 // Sea::Crest: worked out here, pixel by pixel, because on the grid so narrow a wave would fall apart into beads.
 float crest(Texture2D<float4> t, float2 uv, float lasts, float now) {
  if(lasts<=0.) return 0.;
  float2 at=uv*float2(1152.,576.)-.5, f=frac(at), sum=0.;
  int2 low=int2(floor(at));
  float weight=0.;
  for(int k=0;k<4;k++) {
   int2 c=low+int2(k&1,k>>1);
   float2 v=t.Load(int3((c.x+1152)%1152,clamp(c.y,0,575),0)).rg;
   float w=v.x<0. ? 0. : ((k&1) ? f.x : 1.-f.x)*((k>>1) ? f.y : 1.-f.y);
   sum+=v*w; weight+=w;
  }
  if(weight<.25) return 0.;
  float turns=(now-sum.x/weight)/lasts;
  return turns>0. && turns<1. ? sum.y/weight*sin(6.2831853*turns) : 0.;
 }
};
Sea tide;
"""
HEAT = """
struct Heat {
 // glowColour() of the physics core, with the brightness spread out for the screen.
 float3 glow(float T) {
  float level=saturate((T-800.)/2200.);
  return float3(1.,exp(.4844-3618.4/max(T,800.)),exp(2.1179-12187./max(T,800.)))*level*(.35+3.*level*level);
 }
 // The same next to a white cloud in the Sun, which has 25,000 candelas for each square metre and is drawn as 1.8 or so. A black body of
 // 1,620 K has as many, one of 1,400 K a tenth and one of 1,900 K ten times that (Wien's law at 560 nm). No film could show a hundred times
 // as much next to the cloud, so what is brighter than it is pressed together. How far is drawn.
 float3 fire(float T) {
  float many=exp(min(25690.*(1./1620.-1./max(T,800.)),12.)), red=2.7*(many<1. ? many : pow(many,.45));
  return float3(1.,exp(.4844-3618.4/max(T,800.)),exp(2.1179-12187./max(T,800.)))*red/(1.+red/12.);
 }
 // cloudSkinTemperature() of the physics core.
 float cloud(float T,float seconds) {
  float seen=min(T,2300.);
  return seen*pow(1.+1.5751e-10*seen*seen*seen*seen*seconds/max(T-.7*seen,1.),-.125);
 }
 // Lava skin: heat conducted up from below equals heat radiated away, as for the melt in the physics core.
 float melt(float T,float seconds) {
  float b=28.35*sqrt(3.1416e-6*seconds), u=T/1000.;
  for(int k=0;k<5;k++) u-=(u+b*u*u*u*u-T/1000.)/(1.+4.*b*u*u*u);
  return u*1000.;
 }
 // Share of the surface that is younger than here. Noise near its middle value forms a network of cracks.
 float younger(float noise) { return tanh(7.4*abs(noise-.5)); }
};
Heat h;
"""
code = NOISE + SEA + HEAT + """
const float R=6371000.;
float3 p=Where/100.;
float3 out3=float3(p.xy,p.z+R);
float r=R*atan2(length(p.xy),out3.z);
float pixel=max(length(fwidth(p))*.6,1e-4);
// Seen at a slant, a pixel covers a long strip of ground. The pictures keep what is sharp across it, and so do the grains,
// though not as much, for they would flicker.
float3 acrossX=ddx(p), acrossY=ddy(p);
bool sideways=length(acrossX)>length(acrossY);
float slant=clamp(max(length(acrossX),length(acrossY))/max(min(length(acrossX),length(acrossY)),1e-6),1.,8.), fine=pixel/sqrt(slant);
int looks=int(ceil(slant));

// The real Earth, looked up by latitude and longitude. The scene is left-handed, so +Y is south.
float3 d=normalize(out3);
float3 e=normalize(d.x*East-d.y*North+d.z*Up);
float2 uv=float2(atan2(e.y,e.x)/6.2831853+.5,.5-asin(clamp(e.z,-1.,1.))/3.14159265);
float mapMip=max(0.,log2(pixel/4892.));
float3 map=Texture2DSampleLevel(Earth,EarthSampler,uv,mapMip).rgb;
float finest=4892.;
float3 plain=map;
// Every sea and lake on that map has at least ten times as much blue as red, and no land has more than equal parts.
float water=smoothstep(2.,5.,map.b/max(map.r,1e-4));
// It is too coarse for bays and islands, but where the heights of the land are known, whatever slopes is land.
water*=1.-smoothstep(.004,.02,Tilt);

// Satellite pictures around the place that matters, each laid over the wider one before.
float3 apart=float3(d.xy*R,(d.z-1.)*R)-SharpAt;
float2 at=float2(dot(apart,SharpEast),-dot(apart,SharpNorth))/24000.;
float2 strip=sideways ? ddx(at) : ddy(at);
float4 s;
// The pictures are stretched so that pale ground is nearly white. In those that ESA makes itself, full white sends back only 25% of the light
// (Sentinel-2 Level-2A Product Definition Document 2.5.5, Table 2-VI). Read as a photo it would be a snowfield. How these were stretched
// is not published. That full white becomes 38% is our own, for the light of roofs and of dry ground.
#define GROUND(C) ((C)/(1.+1.6*(C)))
#define NEARS View.SharedTrilinearClampedSampler // one for all of them: Unreal only has room for 16
#define LOOK(T,Wide,Metres) { s=0.; for(int k=0;k<looks;k++) s+=Texture2DSampleLevel(T,NEARS,(at+strip*((k+.5)/looks-.5))/Wide+.5,log2(pixel/slant/Metres)); s/=looks; s.rgb=GROUND(s.rgb); }
float4 sharp=Sharp*step(0.,dot(d,SharpAt+float3(0.,0.,R))); // and not on the far side of the globe
float atMax=max(abs(at.x),abs(at.y));
float3 match=1.;
// Where a point of a picture covers many on the screen, what stands out from its surroundings is made to stand out more, for the pictures
// are softer than their points. How much does so is also how rough the ground is, for the finer detail that is drawn below.
float uneven=0.;
#define CRISP(T,Wide,Metres) { float far4=1.-smoothstep(.3*Metres,1.5*Metres,fine); if(far4>0.) { \
 float3 soft=GROUND(Texture2DSampleLevel(T,NEARS,at/Wide+.5,2.2).rgb), stands=s.rgb-soft; \
 uneven=lerp(uneven,saturate(3.*dot(abs(stands),.333)/max(dot(soft,.333),.01)),seen); s.rgb=clamp(s.rgb+.5*far4*stands,.55*s.rgb,1.5*s.rgb); } }
if(sharp.a>0. && atMax<64.*.49) {
 LOOK(Near3,64.,750.)
 float seen=s.a*sharp.a*(1.-smoothstep(.40,.49,atMax/64.));
 // They are brighter than the map in places, so give them its colours averaged over 48 km.
 // Only how bright they are: beside a sea, which has other colours on the two, the land would turn blue.
 match=clamp((dot(Texture2DSampleLevel(Earth,EarthSampler,uv,3.3).rgb,.333)+.01)/(dot(GROUND(Texture2DSampleLevel(Near3,NEARS,at/64.+.5,6.).rgb),.333)+.01),.75,1.3);
 match=lerp(1.,match,seen);
 map=lerp(map,s.rgb*match,seen), finest=lerp(finest,750.,seen);
}
if(sharp.b>0. && atMax<16.*.49) {
 LOOK(Near2,16.,187.)
 float seen=s.a*sharp.b*(1.-smoothstep(.40,.49,atMax/16.));
 CRISP(Near2,16.,187.)
 map=lerp(map,s.rgb*match,seen), finest=lerp(finest,187.,seen);
}
if(sharp.g>0. && atMax<4.*.49) {
 LOOK(Near1,4.,47.)
 float seen=s.a*sharp.g*(1.-smoothstep(.40,.49,atMax/4.));
 CRISP(Near1,4.,47.)
 map=lerp(map,s.rgb*match,seen), finest=lerp(finest,47.,seen);
}
if(sharp.r>0. && atMax<.49) {
 LOOK(Near0,1.,11.7)
 float seen=s.a*sharp.r*(1.-smoothstep(.40,.49,atMax));
 CRISP(Near0,1.,11.7)
 map=lerp(map,s.rgb*match,seen), finest=lerp(finest,11.7,seen);
}

// Bright deserts are burnt out in those pictures: white, where the wide map of the Earth still has their colour. Snow is white in both.
map=lerp(map,dot(map,.333)*plain/max(dot(plain,.333),.01),.55*smoothstep(.22,.34,min(map.r,min(map.g,map.b)))*(1.-smoothstep(2.,5.,plain.b/max(plain.r,1e-4))));

// Borders and coasts, from how far away the nearest one is.
float2 border=0.;
float coast=40000.;
if(Look.x>0. || Paint.x>2.5) {
 border=Texture2DSampleLevel(Borders,BordersSampler,uv,mapMip).rg*40000.;
 coast=border.g; // metres to the nearest
 // At the edge of the globe one pixel covers more than the 40 km that the picture knows about, so they fade out before that.
 // Close up they fade out too: between its points, 4.9 km apart, the picture no longer knows where the line itself runs.
 border=(1.-smoothstep(max(pixel*.2,250.),max(pixel*1.15,900.),border))*Look.x*(1.-smoothstep(14000.,26000.,pixel))*smoothstep(300.,900.,pixel);
}

// Map overlay mode discards all surface shading, weather, craters, lights and cloud shadows.
if(Paint.x>0.) {
 // Where this place is on the scale.
 float2 on=float2(-1.,0.);
 float jumps=0.;
 if(Paint.x<1.5) on=tide.between(Field,float2(atan2(p.y,p.x)/6.2831853+.5/Paint.y,(log(1.+r/2000.)/9.2592*(Paint.w-1.)+.5)/Paint.w),true);
 else if(Paint.x<2.5) {
  float2 along=float2(dot(d,SheetEast),dot(d,SheetNorth));
  float2 place=along/max(length(along),1e-9)*atan2(length(along),dot(d,SheetUp))*R/Paint.y;
  if(max(abs(place.x),abs(place.y))<1.) { on=tide.between(Field,place*.5+.5,false); jumps=tide.ashore(Field,place*.5+.5); }
 }
 else if(Paint.x<3.5) on=tide.between(Field,float2(uv.x,1.-uv.y),true);

 // The Earth in dim greys, with its hills showing through the colours. Mixed as the screen shows them, so that they
 // look as they do in the key.
 float3 grey=float3(.299,.587,.114);
 float3 land=lerp(map,plain,water); // the pictures show the same sea in many shades
 float light=pow(max(dot(land,grey),1e-4),.4545), around=pow(max(dot(Texture2DSampleLevel(Earth,EarthSampler,uv,max(5.,log2(pixel/4892.)+3.)).rgb,grey),1e-4),.4545);
 float3 base=lerp(light.xxx,pow(max(land,1e-5),.4545),.3)*.85+.04;
 float cover=smoothstep(.4,.6,on.g)*smoothstep(-.01,.05,on.r)*.84;
 float3 ink=Texture2DSampleLevel(Ramp,RampSampler,float2((saturate(on.r)*255.+.5)/256.,.5),0.).rgb;
 float3 seen3=lerp(base,ink*lerp(1.,clamp(light/around,.6,1.35),.45),cover);
 // The people: a picture of its own, in the colours of the screen, laid over darker ground so that nothing but them is bright.
 if(Paint.x>3.5) {
  float2 along2=float2(dot(d,SheetEast),dot(d,SheetNorth));
  float2 place2=along2/max(length(along2),1e-9)*atan2(length(along2),dot(d,SheetUp))*R/Paint.y;
  float4 folk=max(abs(place2.x),abs(place2.y))<1. ? Texture2DSampleLevel(Field,FieldSampler,place2*.5+.5,0.) : 0.;
  seen3=base*.42*(1.-folk.a)+folk.rgb;
 }
 // Lines at the stops of the scale, where they are not too close together to see. None where the value stays the same, or
 // a whole area that lies at a stop, such as one with a chance of dying of 1%, would be one white line, and so would the last digits of its numbers. None where it jumps either.
 float steps=on.r*Paint.z, turns=fwidth(steps), wide=max(turns,1e-5);
 float edge=(1.-smoothstep(.45,1.1,abs(frac(steps+.5)-.5)/wide))*step(.5,steps)*step(steps,Paint.z-.5)*(1.-smoothstep(.2,.5,wide))*step(jumps,.5)*step(.99,on.g)*step(1e-4,turns);
 seen3=lerp(seen3,1.,edge*.65);
 // A dashed red line where people start to die, and a thick one where most do, both with a dark edge, or they would be lost on red.
 float turn=max(fwidth(on.r),1e-6), drawn=step(.99,on.g)*step(1e-6,turns)*(1.-smoothstep(.02,.05,turn));
 float2 few=abs(on.rr-Danger.xz)/turn, many=abs(on.rr-Danger.yw)/turn;
 float thin=min(few.x,few.y), thick=min(many.x,many.y);
 // The thin one is dashed. Its dashes lie still on the ground, along whichever way the line runs there, east or north.
 float2 there=float2(uv.x*2.*sin(uv.y*3.1415927),uv.y)*3.1415927*R, tilt=float2(ddy(on.r),-ddx(on.r));
 float2 runs=abs(ddx(there)*tilt.x+ddy(there)*tilt.y);
 thin+=8.*step(.62,frac((runs.x>runs.y ? there.x : there.y)/exp2(ceil(log2(9.*max(length(fwidth(there)),1e-3))))));
 seen3=lerp(seen3,float3(.07,.03,.03),.8*drawn*saturate((1.-smoothstep(1.7,2.7,thin))+(1.-smoothstep(3.1,4.1,thick))));
 seen3=lerp(seen3,float3(1.,.416,.353),drawn*saturate((1.-smoothstep(.6,1.4,thin))+(1.-smoothstep(1.7,2.5,thick))));
 // Coasts and borders are white, or dark where the colours are too pale for white to be seen on them.
 seen3=lerp(seen3,lerp(1.,.08,smoothstep(.48,.62,dot(seen3,grey))),saturate(border.g*.4+border.r*.55));
 // Coasts that a tsunami floods are red: dashed where people start to die, and thick where most do.
 // They fade out where the picture of the coasts ends, like the white ones: at the edge of the globe, and very close up.
 float flooded=Paint.x>2.5 && Paint.x<3.5 ? tide.ashore(Field,float2(uv.x,1.-uv.y)) : 0.;
 float2 shore=float2(ddy(coast),-ddx(coast)), goes=abs(ddx(there)*shore.x+ddy(there)*shore.y);
 float dash=step(.62,frac((goes.x>goes.y ? there.x : there.y)/exp2(ceil(log2(9.*max(length(fwidth(there)),1e-3))))));
 if(flooded>.5) {
  float away=max(coast-250.,0.)/pixel, wide2=flooded>1.5 ? 2.4 : 1.4;
  float drawn2=(flooded>1.5 ? 1. : 1.-dash)*(1.-smoothstep(14000.,26000.,pixel))*smoothstep(30.,120.,pixel);
  seen3=lerp(seen3,float3(.07,.03,.03),.8*drawn2*(1.-smoothstep(wide2+.8,wide2+1.8,away)));
  seen3=lerp(seen3,float3(1.,.416,.353),drawn2*(1.-smoothstep(wide2-.5,wide2+.5,away)));
 }
 seen3=saturate(seen3);
 Emissive=lerp(pow((seen3+.055)/1.055,2.4),seen3/12.92,step(seen3,.04045));
 return float4(0.,0.,0.,0.);
}

// Below the detail of the pictures, noise stands in for texture.
float far=smoothstep(150.,2500.,pixel);
float grain=.5;
if(fine<.6*finest || Fronts.w>0. || Look.w>0. || Dusty.y>0. || Dusty.z>0. || (Zones.w>0. && far>0.)) {
 float weight=0., cell=2.;
 grain=0.;
 for(int k=0;k<11;k++) {
  float seen=smoothstep(1.5,6.,cell/fine)*smoothstep(4000.,300.,cell/fine);
  if(seen>0.) { grain+=n.at(p/cell+k*17.3)*seen; weight+=seen; }
  cell*=3.7;
 }
 grain=weight>0. ? grain/weight : .5;
}
// Finer than the pictures, the ground goes on as it is in them: rougher where they are rough, with each finer step somewhat fainter, as in
// photos of land. Woods and meadows are round and full of small shadows. Drawn: nobody knows what lies there.
float detail=.76*(grain-.5);
if(finest<190.) {
 float leafy=saturate(5.*(map.g-max(map.r,map.b))/max(map.g,.01)), cell=1.3*finest, strong=1., sum=0., all=1e-4;
 for(int k=0;k<5;k++) {
  float seen=smoothstep(1.5,5.,cell/fine);
  if(seen<=0.) break;
  float one=n.at(p/cell+k*17.3)-.5;
  sum+=lerp(one,.22-abs(one),leafy)*strong*seen; all+=strong*strong;
  cell*=.42; strong*=.8;
 }
 detail=clamp(sum/sqrt(all)*lerp(.55,2.2,uneven),-.55,.7);
}
float3 c=(map*1.15+.004)*lerp(1.+detail,1.,smoothstep(.05*finest,.6*finest,fine));
// Woods are the darkest green on the pictures. Close up they are made of round crowns some 9 metres apart, lit from the Sun's side, with dark
// gaps between them. Where the woods are is real, where each tree stands is drawn.
float woods=finest<190. ? saturate(6.*(map.g-max(map.r,map.b))/max(map.g,.01)-.15)*(1.-smoothstep(.055,.10,dot(map,.333)))*(1.-water)*smoothstep(1.3,4.5,9./fine) : 0.;
if(woods>0.) {
 float2 q=p.xy/9., cell2=floor(q), f2=q-cell2, to2=0.;
 float near2=9., luck2=.5;
 for(int k=0;k<9;k++) {
  float2 other=float2(k%3,k/3)-1., id=cell2+other, rnd=frac(sin(float2(dot(id,float2(127.1,311.7)),dot(id,float2(269.5,183.3))))*43758.5453);
  float wide2=.52+.34*frac(rnd.x*7.3+rnd.y*3.1);
  float2 off=(f2-other-.1-.8*rnd)/wide2;
  float far2=dot(off,off);
  if(far2<near2) near2=far2, to2=off, luck2=frac(rnd.x*3.7+rnd.y*9.1);
 }
 float high2=sqrt(saturate(1.-near2)), sunny=saturate(dot(normalize(float3(to2,high2+.3)),Sun.xyz))/max(Sun.z,.3);
 // 1 or so on average, so that the woods stay as dark as they are on the pictures.
 c*=lerp(1.,1.12*lerp(.32,1.,high2)*(.45+.75*min(sunny,2.))*(.78+.44*luck2),woods);
}

// The sea of an Earth that turns more slowly. Where it is and how deep comes from the model, its colours and those of its floor are drawn.
float drowned=0.;
if(Dusty.z>0.) {
 float2 at4=float2(uv.x,1.-uv.y), cell4=float2(1./2160.,1./1080.);
 #define FLOOR(X,Y) Texture2DSampleLevel(Buried,BuriedSampler,at4+float2(X,Y)*cell4,0.)
 float4 sea4=FLOOR(0.,0.);
 bool rush=Dusty.w>1.5, tide4=Dusty.w>3.5;
 float under=tide4 ? Dusty.w-4. : rush ? Dusty.w-2. : Dusty.w;
 float comes=max(smoothstep(-.002,.002,Dusty.z-sea4.r),under), goes=smoothstep(-.002,.002,Dusty.z-sea4.g)*(1.-under);
 float deep4=max(Dusty.z*sea4.a-sea4.b,0.), mud=0.;
 if(rush) {
  float level=Texture2DSampleLevel(Waves,WavesSampler,at4,0.).r;
  deep4=max(level-sea4.b,0.);
  comes=max(smoothstep(0.,tide4 ? .004 : .03,level-sea4.b),under), goes=(1.-comes)*(tide4 ? sea4.r : 1.);
  // What the water has torn from the land makes it brown where it is shallow.
  mud=exp(-deep4/(tide4 ? .06 : .7))*(1.-water);
 }
 // Light from the north-west on its mountains, steeper than they are.
 float lit=clamp(1.+.22*((FLOOR(1.,0.).b-FLOOR(-1.,0.).b)-(FLOOR(0.,1.).b-FLOOR(0.,-1.).b)),.55,1.5);
 float3 bed=lerp(float3(.36,.30,.21),float3(.13,.125,.125),smoothstep(.1,4.5,-sea4.b))*(.8+.4*grain)*lit;
 float3 brine=lerp(lerp(float3(.030,.105,.130),float3(.010,.028,.066),1.-exp(-deep4/.15)),float3(.150,.115,.075),.8*mud);
 drowned=(1.-water)*comes;
 c=lerp(lerp(c,bed,water*goes),brine,drowned);
 water=max(water*(1.-goes),comes);
}

// Water mirrors the sky to whoever stands beside it. From higher up its waves are too small to do that, and the pictures from space show it as it looks from there.
float wet=water*Street.x;

// The waves of a tsunami. How high they stand and where they are comes from the simulation. Colours and the light on
// their slopes are drawn, because even a wave of 100 m is far too flat to see from space.
float swell=0.;
if(Tide.x>0.) {
 float2 sea=float2(uv.x,1.-uv.y), cell=float2(1./1152.,1./576.);
 // Slopes over a cell, or over a third of one where the narrow wave is.
 cell*=Tide.y>0. ? .35 : 1.;
 #define SWELL(X,Y) tide.strength(Texture2DSampleLevel(Waves,WavesSampler,sea+float2(X,Y)*cell,0.).r+tide.crest(Crest,sea+float2(X,Y)*cell,Tide.y,Tide.z))
 swell=SWELL(0.,0.);
 float slope=SWELL(-1.,0.)-SWELL(1.,0.)+SWELL(0.,1.)-SWELL(0.,-1.);
 c=lerp(c,tide.colour(swell)*clamp(1.+1.6*slope,.35,1.9),saturate(abs(swell)*2.6)*lerp(.3,.85,smoothstep(60.,1500.,pixel))); // close up, the waves can be seen as they are
}

c=lerp(c,float3(.62,.72,.80),border.g*lerp(.30,.14,far));
c=lerp(c,float3(.95,.80,.45),border.r*lerp(.65,.42,far)*(1.-.75*drowned));

// Illustrative weather. Where the blast or the falling debris warms the air enough, it goes.
float cloud=0.;
if(Zones.w>0. && far>0.) {
 float2 drift; sincos(Drift,drift.y,drift.x);
 float3 q=float3(e.x*drift.x+e.y*drift.y,e.y*drift.x-e.x*drift.y,e.z)*7.; // where this air was before the Earth stopped
 float3 swirl=float3(n.at(q*.8+3.),n.at(q*.8+19.),n.at(q*.8+37.))-.5;
 q+=swirl*2.4;
 cloud=.5*n.at(q)+.27*n.at(q*2.3+5.)+.14*n.at(q*5.1+9.)+.09*n.at(q*12.+2.);
 cloud=smoothstep(.5,.72,cloud)*far;
 cloud*=smoothstep(.93,1.07,r/max(Look.z,1.)+(grain-.5)*.1);
}
// How far the blast has got in this direction.
float front=Fronts.x;
float2 blow=0.;
if(Since.x>0.) {
 float2 way=float2(atan2(abs(p.y),p.x)/3.14159265,log(1.+r/2000.)/9.2592);
 blow=Texture2DSampleLevel(Blast,BlastSampler,(way*float2(63.,255.)+.5)/float2(64.,256.),0.).rg;
 front=Since.y>0. ? (Since.y-blow.g)*340. : 0.;
}
c=lerp(c,float3(.72,.74,.77),cloud*.9*Zones.w);

// Debris hides the ground once it is a few centimetres deep: thickness = D^4 / (112 r^3), Eq. 47. In the sea it sinks,
// until it has filled that. 60 m stands for the depth of a sea near land.
float D=Fronts.w;
float3 lava=0.;
if(D>0.) {
 float3 rock=lerp(float3(.085,.072,.062),float3(.24,.205,.165),grain);
 float x=D/max(r,1.);
 float deep=D*x*x*x/112.;
 float landed=max(step(r,Melt.w),step(r,Look.y));
 c=lerp(c,rock,(1.-exp(-deep/lerp(.05,60.,water*step(Melt.w,r))))*landed);
 float pool=1.-smoothstep(Melt.w*.93,Melt.w,r+(grain-.5)*Melt.w*.12);
 if(pool>0. && Melt.x>0.) {
  // Its skin cools and tears open again as the crater moves, so it is of every age since the impact.
  float s=max(Melt.w,1.)/5.;
  float rough=.45*n.at(p/s)+.3*n.at(p/(s*.31)+7.)+.25*n.at(p/(s*.09)+13.);
  c=lerp(c,lerp(float3(.035,.030,.027),float3(.11,.095,.085),rough),pool*.9);
  lava=h.glow(h.melt(Melt.x,Melt.y*h.younger(rough)))*pool;
 }
}
// The same for debris that was simulated.
float buried=0.;
if(Look.w>0.) {
 float2 share=Texture2DSampleLevel(Buried,BuriedSampler,float2(atan2(p.y,p.x)/6.2831853+.5/Look.w,(log(1.+r/2000.)/9.2592*95.+.5)/96.),0.).rg;
 buried=lerp(share.r,share.g,water);
 c=lerp(c,lerp(lerp(float3(.085,.072,.062),float3(.24,.205,.165),grain),float3(.34,.325,.305)*(.8+.4*grain),Dusty.x),buried);
 wet*=1.-buried;
}
// Snow, and ice on the sea. How ragged their edges are is drawn.
if(Dusty.y>0.) {
 float2 cold=Texture2DSampleLevel(Buried,BuriedSampler,float2(uv.x,1.-uv.y),0.).rg;
 float lies=lerp(cold.r,cold.g,water), rag=.5*n.at(e*45.)+.3*n.at(e*210.+5.)+.2*n.at(e*1100.+9.);
 lies=smoothstep(.2,.8,lies+(rag-.5)*1.1*(1.-abs(2.*lies-1.)));
 c=lerp(c,lerp(float3(.66,.73,.80),float3(.84,.87,.90),.35*grain+.65*rag)*(1.-.10*water),lies*.96);
 wet*=1.-lies;
}
// The sea around the hole that an asteroid makes in it: white where the water from it has come down, where the surface
// is steep, and where the hole has fallen in. How steep and where comes from the model. How white that is, how it
// breaks up and how long it lasts is drawn.
if(Foam.x>0.) {
 float x=Foam.x/max(r,1.), late=Foam.z/max(Foam.w,1.);
 // As thick as the debris of a crater that wide. A metre of falling water beats the sea white. Less comes down in rays,
 // like the curtain that it falls from.
 float2 ray=p.xy/max(length(p.xy),1.);
 float rays=.6*n.at(float3(ray*9.,3.))+.4*n.at(float3(ray*31.,8.));
 float fallen=(1.-exp(-Foam.x*x*x*x/112.*exp(5.*(rays-.5))))*step(.5*Foam.x,r)*step(r,Foam.y);
 float shut=smoothstep(1.5,3.,late)*(1.-smoothstep(.45*Foam.x,.6*Foam.x,r));
 float steep=smoothstep(.06,.35,length(cross(normalize(Normal),d)));
 float lace=.45*n.at(p/(Foam.x*.03))+.3*n.at(p/(Foam.x*.009)+7.)+.25*n.at(p/(Foam.x*.0025)+13.);
 float white=max(max(fallen,shut)*exp(-max(late-3.,0.)*.09),steep);
 c=lerp(c,lerp(float3(.30,.42,.50),float3(.82,.86,.89),lace),smoothstep(.0,.5,white*1.35-lace*.75));
}
// Lights of towns at night, from a real picture. They go out where the blast has wrecked wooden houses, and under debris.
// How bright they look is drawn.
float3 town=0.;
// The shadow of the Moon: how much of the Sun it hides from here, as two discs that slide over each other. The Sun is 0.00465 wide on
// each side of its middle, in radians. The lamps of the towns come on in it.
float hidden=0.;
if(Eclipse.w>0.) {
 float3 there=Eclipse.xyz-d;
 float wide=asin(saturate(Eclipse.w/length(there))), apart=acos(clamp(dot(normalize(there),normalize(Sun.xyz)),-1.,1.));
 hidden=min(1.,wide*wide/(.00465*.00465))*(1.-smoothstep(abs(wide-.00465),wide+.00465,apart));
 c*=1.-.985*hidden;
}
float dark=(1.-smoothstep(-.14,.04,dot(d,Sun.xyz)-Sun.w)*(1.-smoothstep(.9,1.,hidden)))*saturate(2.-Sun.w);
// Dry foliage burnt by the fireball, then blast damage tints. None of that at sea.
float3 calm=c;
c*=lerp(1.,.42,(1.-smoothstep(Zones.z*.97,Zones.z*1.01,r))*step(1.,Zones.z));
float inWood=1.-smoothstep(Zones.x*.97,Zones.x*1.01,r), inGlass=1.-smoothstep(Zones.y*.97,Zones.y*1.01,r);
if(Since.x>0.) inWood=smoothstep(-.02,.04,blow.r-10.196), inGlass=smoothstep(-.02,.04,blow.r-6.551); // 26.8 and 0.7 kPa
inWood*=step(1.,Zones.x)*step(r,front), inGlass*=step(1.,Zones.y)*step(r,front);
c=lerp(c,c*float3(1.5,.72,.55),inWood*.55);
c=lerp(c,c*float3(1.25,1.1,.72),inGlass*(1.-inWood)*.45);
c=lerp(c,calm,water);
if(dark>0.) {
 float lamps=Texture2DSampleLevel(Lights,LightsSampler,uv,max(0.,log2(pixel/4892.))).r;
 float thrown=D>0. ? D*D*D*D/(112.*max(r*r*r,1.))*step(r,max(Melt.w,Look.y)) : 0.;
 float shone=lamps*(.25+1.6*lamps);
 if(Street.x>0.) {
  // From within a town the lamps stand along the streets, which M_Houses draws. Little of that gets to the ground between them. What is
  // farther away than those streets is hidden by its own houses, and one sees one window in seven of them: 4 metres wide, 3 high.
  // Those that are smaller than a pixel are drawn together. Which ones are lit, and that they send out 0.6 of what the streets do, is our own.
  float3 way=(Where-Eye)/100., aside=normalize(cross(d,abs(d.z)<.9 ? float3(0.,0.,1.) : float3(1.,0.,0.)));
  float thin=min(length(acrossX),length(acrossY)), beyond=smoothstep(.7,3.,thin), wide=4.*exp2(ceil(max(log2(thin/2.7),0.)));
  // The rows go up on the picture: over level land that is with the distance, seen from Street.z metres above it, and on a slope with its height.
  float away=max(length(way-d*dot(way,d)),1.), shell=floor(8.*log2(away)), row=floor((Street.z*log(away)+dot(way,d))/(.75*wide));
  float u=n.hash(float3(floor(atan2(dot(way,cross(d,aside)),dot(way,aside))*exp2(shell/8.)/wide),row,shell)), dense=sqrt(max(lamps,1e-4))*(.5+n.at(p/1500.));
  float windows=lerp(step(1.-.14*dense,u)/.14,4.*u*u*u*dense,saturate(log2(wide/4.)/4.));
  shone=Street.y*lerp(.15*sqrt(max(lamps,1e-4)),.6*windows,beyond);
 }
 town=float3(1.,.66,.30)*shone*dark*(1.-inWood)*(1.-drowned)*exp(-thrown/.02)*(1.-buried)*(1.-.75*cloud*Zones.w);
}

float3 lines=0.;
lines+=c*abs(swell)*.05; // so that they can be made out at night
lines+=town;
lines+=float3(.45,.75,1.)*n.wave(r,front,Since.z,pixel);
lines+=float3(.55,.95,.5)*n.ring(r,Fronts.y,pixel*1.,pixel)*.4;
lines+=float3(1.,.645,.014)*n.ring(r,Fronts.z,pixel*1.,pixel)*.9*step(.5,frac(atan2(p.y,p.x)*19.1));
// The shadow of the mushroom cloud: how much dust and water lies between here and the sun.
if(MistLean.w>0.) {
 float3 q3=float3(p.xy*(r/max(length(p.xy),1.)),length(out3)-R), sun=normalize(MistSun.xyz);
 q3.x-=MistLean.z; q3.xy-=MistLean.xy*q3.z; sun.xy-=MistLean.xy*sun.z;
 float a=dot(sun.xy,sun.xy), b=dot(q3.xy,sun.xy), root=b*b-a*(dot(q3.xy,q3.xy)-MistSize.x*MistSize.x);
 if(root>0.) {
  float2 slab=(MistSize.yz-q3.z)/max(sun.z,.05);
  float from=max((-b-sqrt(root))/a,max(slab.x,0.)), to=min((-b+sqrt(root))/a,slab.y);
  if(to>from) {
   float deep=0., invMR=1./MistSize.x, invMSpan=1./(MistSize.z-MistSize.y);
   bool linPow=MistSun.w==1.;
   for(int k=0;k<24;k++) {
    float3 m=q3+sun*lerp(from,to,(k+.5)/24.);
    float qx=length(m.xy)*invMR;
    float3 stops=Texture3DSampleLevel(Mist,MistSampler,float3(linPow ? qx : pow(qx,MistSun.w),(m.z-MistSize.y)*invMSpan,MistSize.w),0).rgb;
    deep+=stops.r+stops.g+.244*stops.b;
   }
   deep*=(to-from)/24000.;
   c*=lerp(1.,.22+.78*exp(-deep)+.2*(1.-exp(-deep))*2./(2.+.2*deep),MistLean.w);
  }
 }
}
Emissive=lines+lava;
return float4(c,wet);
"""


def import_texture(file, **properties):
    name = os.path.splitext(file)[0]
    if WANTED and assets.does_asset_exist("/Game/Materials/T_" + name):
        return assets.load_asset("/Game/Materials/T_" + name)
    task = u.AssetImportTask()
    for key, value in {
        "filename": os.path.join(os.path.dirname(os.path.abspath(__file__)), "Source", file),
        "destination_path": "/Game/Materials",
        "destination_name": "T_" + name,
        "automated": True,
        "replace_existing": True,
        "save": True,
        "factory": u.TextureFactory(),  # the newer importer keeps the full path of the file in the asset
    }.items():
        task.set_editor_property(key, value)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = assets.load_asset("/Game/Materials/T_" + name)
    assert texture, name
    for key, value in properties.items():
        texture.set_editor_property(key, value)
    assert assets.save_loaded_asset(texture, False)
    return texture


def map_inputs(mat):
    result = {name: (vector(mat, name), "RGBA") for name in ("Fronts", "Zones", "Since", "Look", "Melt", "Sharp", "Tide", "Paint", "MistSize", "MistLean", "MistSun", "Foam", "Dusty", "Sun", "Eclipse", "Street", "Danger")}
    result |= {name: (vector(mat, name), "RGB") for name in ("East", "North", "Up", "SharpAt", "SharpEast", "SharpNorth", "SheetUp", "SheetEast", "SheetNorth")}
    for name, texture in {"Earth": earth, "Lights": lights, "Borders": borders, "Near0": earth, "Near1": earth, "Near2": earth, "Near3": earth, "Waves": borders, "Crest": borders, "Blast": borders, "Field": borders, "Ramp": borders, "Buried": borders}.items():
        result[name] = (node(mat, "TextureObjectParameter", parameter_name=name, texture=texture, sampler_type=KINDS[texture]), "")
    result["Mist"] = volume(mat, "Mist")
    result["Drift"] = (node(mat, "ScalarParameter", parameter_name="Drift", default_value=0), "")
    result["Normal"] = (node(mat, "VertexNormalWS"), "")
    result["Eye"] = (node(mat, "CameraPositionWS"), "")
    return result


def volume(mat, name):
    texture = assets.load_asset("/Engine/EngineResources/DefaultVolumeTexture")
    kind = "COLOR" if texture.get_editor_property("srgb") else "LINEAR_COLOR"
    return (node(mat, "TextureObjectParameter", parameter_name=name, texture=texture, sampler_type=getattr(u.MaterialSamplerType, "SAMPLERTYPE_" + kind)), "")


# Never streamed: the first thing on the screen is the whole Earth, which would start as a blur.
earth = import_texture("Earth.jpg", never_stream=True)
borders = import_texture("Borders.png", never_stream=True, srgb=False, compression_settings=u.TextureCompressionSettings.TC_MASKS)
lights = import_texture("Lights.jpg", never_stream=True)
moon = import_texture("Moon.png", never_stream=True)
KINDS = {earth: u.MaterialSamplerType.SAMPLERTYPE_COLOR, lights: u.MaterialSamplerType.SAMPLERTYPE_COLOR, moon: u.MaterialSamplerType.SAMPLERTYPE_COLOR, borders: u.MaterialSamplerType.SAMPLERTYPE_MASKS}
# Waves on water around whoever stands beside it, as a wind of 5 m/s makes them on the open sea. Their mean square slope is
# 0.003 + 0.00512 * 5: Cox & Munk (1954), J. Opt. Soc. Am. 44, 838. That is the square of alpha in Beckmann's distribution, and Unreal's
# roughness is the root of alpha. Those from 23 m to 40 cm long are drawn one by one, with the spectrum of Pierson & Moskowitz (1964),
# J. Geophys. Res. 69, 5181: 0.0081 g^2 / w^5 exp(-1.25 (w0/w)^4) and w0 = 0.877 g / U, with U = 5.3 m/s at 19.5 m. That gives each step
# in length the same slope but for the longest: 0.0081 / 2 for each e-fold of k. Waves too small for a pixel stay in the roughness. Which way they
# run, up to 63 degrees to either side of the wind, is made up, and so is the wind.
#   At = where the eye is along and across the wind in metres, seconds, and whether somebody stands there (0 or 1)
WAVES = """
if(Wet*At.w<.01) return float4(N,lerp(.95,.4111,Wet));
float2 p=At.xy+float2(dot(P,Along),dot(P,Across))/100., dx=ddx(p), dy=ddy(p), slope=0.;
float peak=.2686, k=peak, rest=.0286;
for(int i=0;i<16;i++) {
 float turn=1.1*sin(2.4*i+.6);
 float2 way=float2(cos(turn),sin(turn));
 float each=.00405*log(1.31)*exp(-1.25*peak*peak/(k*k)); // of the mean square slope
 float keep=1.-smoothstep(.9,2.4,k*(abs(dot(dx,way))+abs(dot(dy,way))));
 slope+=keep*sqrt(2.*each)*way*cos(k*dot(p,way)-sqrt(9.81*k)*At.z+1.7*i*i);
 rest-=keep*keep*each;
 k*=1.31;
}
float3 n=normalize(N-Wet*(slope.x*Along+slope.y*Across)), v=-normalize(P);
n=normalize(n+v*max(.02-dot(n,v),0.)); // the far side of a wave is hidden
return float4(n,lerp(.95,sqrt(sqrt(rest)),Wet));
"""
# The hills as they lean, from pictures of the slopes made by UImpactHills, because the pieces of ground are much larger than what they show.
#   Slopes = four squares in one, 6, 24, 192 and 1536 km wide: how much the ground rises to the east and to the north, how much of the sky
#            is open, and whether anything is known there
#   Lit    = the same squares: how much of the Sun gets past the hills
#   Hills  = whether there are any, and whether Lit is ready (0 or 1)
#   HillsAt, HillsEast, HillsNorth = the place in the middle and its axes, as seen in the scene
RELIEF = """
const float R=6371000.;
Open=1.;
Tilt=0.;
if(Hills.x<.5) return float4(N,1.);
float3 p=Where/100., d=normalize(float3(p.xy,p.z+R)), apart=float3(d.xy*R,(d.z-1.)*R)-float3(HillsAt.xy*R,(HillsAt.z-1.)*R);
if(dot(d,HillsAt)<.5) return float4(N,1.);
float2 at=float2(dot(apart,HillsEast),-dot(apart,HillsNorth));
float far=max(abs(at.x),abs(at.y)), pixel=max(length(ddx(at)),length(ddy(at)))*.5;
const float reach[4]={3000.,12000.,96000.,768000.};
float4 s=float4(128./255.,128./255.,1.,1.);
float lit=1.;
for(int i=3;i>=0;i--) {
 if(far>=reach[i]*.995) continue;
 float mip=clamp(log2(pixel/(reach[i]/512.)),0.,5.), edge=exp2(mip)/2048.;
 float2 uv=(clamp(at/reach[i]*.5+.5,edge,1.-edge)+float2(i&1,i>>1))*.5;
 float4 t=Slopes.SampleLevel(View.MaterialTextureBilinearClampedSampler,uv,mip).bgra; // in memory blue comes first
 float share=t.a*(1.-smoothstep(.85,.99,far/reach[i]));
 s=lerp(s,t,share);
 if(Hills.y>.5) lit=lerp(lit,Lit.SampleLevel(View.MaterialTextureBilinearClampedSampler,uv,0.).r,share);
}
float2 lean=(s.rg*255.-128.)/127.;
lean*=abs(lean)*2.;
Open=s.b;
Tilt=length(lean);
return float4(normalize(d-lean.x*HillsEast-lean.y*HillsNorth),lit);
"""
ground = material("M_Ground", tangent_space_normal=False)
where = node(ground, "WorldPosition")
params = map_inputs(ground)
relief = custom(
    ground,
    RELIEF,
    {
        "Where": (where, ""),
        "N": (node(ground, "VertexNormalWS"), ""),
        "Hills": (vector(ground, "Hills"), "RGBA"),
        **{name: (vector(ground, name), "RGB") for name in ("HillsAt", "HillsEast", "HillsNorth")},
        **{name: (node(ground, "TextureObjectParameter", parameter_name=pin, texture=borders, sampler_type=KINDS[borders]), "") for name, pin in {"Slopes": "Slopes", "Lit": "Sunlit"}.items()},
    },
    extra=(("Open", u.CustomMaterialOutputType.CMOT_FLOAT1), ("Tilt", u.CustomMaterialOutputType.CMOT_FLOAT1)),
)
shade = custom(
    ground,
    code,
    {"Where": (where, ""), "Tilt": (relief, "Tilt"), **params},
    extra=(("Emissive", u.CustomMaterialOutputType.CMOT_FLOAT3),),
)
# In the shadow of a hill only the light of the sky is left, as in that of the mushroom cloud.
shaded = custom(ground, "return Colour*lerp(.22,1.,Relief.a);", {"Colour": (mask(ground, shade, "rgb"), ""), "Relief": (relief, "")}, u.CustomMaterialOutputType.CMOT_FLOAT3)
output(shaded, "", "BASE_COLOR")
output(relief, "Open", "AMBIENT_OCCLUSION")
output(shade, "Emissive", "EMISSIVE_COLOR")
# Water has a refractive index of 1.33 and sends back 2% of what falls straight on it.
shines = node(ground, "LinearInterpolate", const_a=0.12, const_b=0.25)
assert lib.connect_material_expressions(mask(ground, shade, "a"), "", shines, "Alpha")
output(shines, "", "SPECULAR")
waves = custom(
    ground,
    WAVES,
    {
        "Wet": (mask(ground, shade, "a"), ""),
        "P": (node(ground, "WorldPosition", world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), ""),
        "N": (mask(ground, relief, "rgb"), ""),
        "Along": (vector(ground, "SeaAlong"), "RGB"),
        "Across": (vector(ground, "SeaAcross"), "RGB"),
        "At": (vector(ground, "SeaAt"), "RGBA"),
    },
)
output(mask(ground, waves, "rgb"), "", "NORMAL")
output(mask(ground, waves, "a"), "", "ROUGHNESS")
finish(ground)

# The simulated rock. It uses the ground's own map lookup so that the two meet without a seam, but looks the
# map up where the rock came from, so the continents are carried along and torn apart.
#   From = direction from Earth's centre to where it lay (x, y)
#   Rock = depth it came from in particle spacings, shock pressure in GPa
#   Hot  = its temperature as a share of 2550 K
#   View = cut open to show the shock wave (0 or 1), seconds since the impact
fluid = material("M_Fluid")
fluid_code = code
for old, new in (
    ("float3 d=normalize(out3);", "float3 d=float3(From,sqrt(max(0.,1.-dot(From,From))));"),
    ("c=lerp(c,float3(.72", "cloud*=1.-smoothstep(.65,.9,Rock.x);\nc=lerp(c,float3(.72"),
    (
        "float3 lines=0.;",
        """float rough=.5*n.at(p/9.e3)+.3*n.at(p/2.7e4+7.)+.2*n.at(p/8.e4+13.);
float3 stone=lerp(float3(.055,.047,.042),float3(.23,.20,.17),rough);
c=lerp(c,stone,smoothstep(.75,1.3,Rock.x));
// The splash stretches the surface at a steady rate, so its parts are of every age since the impact.
float inside=Hot.r*2550.;
float skin=lerp(h.melt(inside,View.y*h.younger(rough)),inside,View.x);
float3 lines=c*.3*View.x; // light for the cut face
// Pressure from 1 to 300 GPa on a logarithmic scale.
float shock=saturate(log2(max(Rock.y,1.))/8.2)*View.x;
lines+=lerp(float3(.05,.25,.9),float3(.75,.95,1.),shock)*shock*1.6;
lines+=h.glow(skin)*(1.-.8*shock);""",
    ),
    # Fronts run over the ground, not through the rock, and lamps stand on it.
    ("lines+=town;", "lines+=town*(1.-smoothstep(.75,1.3,Rock.x));"),
    ("lines+=float3(.45,.75,1.)*n.wave(r,front", "lines+=float3(.45,.75,1.)*(1.-smoothstep(.75,1.3,Rock.x))*n.wave(r,front"),
    ("n.ring(r,Fronts.y", "(1.-smoothstep(.75,1.3,Rock.x))*n.ring(r,Fronts.y"),
):
    assert fluid_code.count(old) == 1, old
    fluid_code = fluid_code.replace(old, new)


def coordinates(mat, index):
    return node(mat, "TextureCoordinate", coordinate_index=index)


params = map_inputs(fluid) | {
    "Tilt": (node(fluid, "Constant", r=0), ""),
    "View": (vector(fluid, "View"), "RGBA"),
    "Where": (node(fluid, "WorldPosition"), ""),
    "From": (coordinates(fluid, 0), ""),
    "Rock": (coordinates(fluid, 1), ""),
    "Hot": (node(fluid, "VertexColor"), ""),
}
shade = custom(
    fluid,
    fluid_code,
    params,
    extra=(("Emissive", u.CustomMaterialOutputType.CMOT_FLOAT3),),
)
output(mask(fluid, shade, "rgb"), "", "BASE_COLOR")
output(shade, "Emissive", "EMISSIVE_COLOR")
output(node(fluid, "Constant", r=0.95), "", "ROUGHNESS")
output(node(fluid, "Constant", r=0.12), "", "SPECULAR")
finish(fluid)

# Spray: each lump of the simulation is a cloud of fragments, so it is drawn as a soft, ragged puff. Only its
# place, spread, temperature and cooling skin are calculated; the raggedness, and how much light a thin cloud lets
# through, are for looks.
spray = material(
    "M_Spray",
    blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
spray_vertex = node(spray, "VertexColor")
puff = custom(
    spray,
    NOISE
    + HEAT
    + """
float3 q=float3(At*float2(3.4,1.5),Seed.x*31.+Seed.y*17.);
float ragged=.55*n.at(q)+.3*n.at(q*2.7+5.)+.15*n.at(q*6.1+9.);
// One that flies past is drawn out into threads, each with ends of its own.
float2 wide1=float2(length(float2(ddx(At.x),ddy(At.x))),length(float2(ddx(At.y),ddy(At.y))));
float drawn=smoothstep(1.2,2.4,wide1.x/max(wide1.y,1e-9));
float thread=.6*n.at(float3(At.x*8.,At.y*.6,Seed.x*53.+Seed.y*29.))+.4*n.at(float3(At.x*21.,At.y*.9,Seed.x*11.+Seed.y*71.));
float body=saturate(1.-length(At*float2(1.,lerp(1.,.6+.9*thread,drawn)))*(.75+.7*ragged));
body*=lerp(1.,smoothstep(.30,.62,thread),drawn);
float3 up=normalize(float3(Where.xy/100.,Where.z/100.+6371000.));
float day=saturate(dot(up,normalize(Sun))*3.+.25)*length(Sun);
// A cloud flying apart grows in area with the square of time, which sets how old each part of its surface is.
float age=Seconds*(1.-sqrt(1.-h.younger(ragged)));
float3 dusty=lerp(float3(.03,.026,.023),float3(.16,.135,.115),ragged)*(.05+.95*day);
return float4(dusty+h.glow(h.cloud(Hot.r*2550.+Hot.g*25500.,age)),smoothstep(.02,.5,body)*.8*Cover);
""",
    {
        "At": (coordinates(spray, 0), ""),
        "Seed": (coordinates(spray, 1), ""),
        "Hot": (spray_vertex, ""),
        "Cover": (spray_vertex, "A"),
        "Seconds": (node(spray, "ScalarParameter", parameter_name="Seconds", default_value=0), ""),
        "Where": (node(spray, "WorldPosition"), ""),
        "Sun": (vector(spray, "SunDirection"), "RGB"),
    },
)
output(mask(spray, puff, "rgb"), "", "EMISSIVE_COLOR")
# Fades out where it meets the ground, over about the size of a puff.
fade = node(spray, "DepthFade")
assert lib.connect_material_expressions(mask(spray, puff, "a"), "", fade, "Opacity")
assert lib.connect_material_expressions(node(spray, "ScalarParameter", parameter_name="Fade", default_value=1e6), "", fade, "FadeDistance")
output(fade, "", "OPACITY")
finish(spray)

# The layer of falling debris high in the air, glowing at its calculated temperature. It is drawn half as opaque
# as calculated so that the ground beneath can still be made out.
sky = material(
    "M_Sky",
    blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
sky_vertex = node(sky, "VertexColor")
veil = custom(
    sky,
    NOISE
    + HEAT
    + """
float3 d=normalize(float3(Where.xy/100.,Where.z/100.+6371000.));
float grain=.5*n.at(d*26.)+.3*n.at(d*71.+4.)+.2*n.at(d*190.+9.);
return float4(float3(.09,.075,.065)*saturate(dot(d,normalize(Sun))*3.+.2)*length(Sun)+h.glow(Hot.r*2550.)*(.5+grain),saturate(Cover*.5*(.6+.8*grain)));
""",
    {
        "Where": (node(sky, "WorldPosition"), ""),
        "Hot": (sky_vertex, ""),
        "Cover": (sky_vertex, "A"),
        "Sun": (vector(sky, "SunDirection"), "RGB"),
    },
)
output(mask(sky, veil, "rgb"), "", "EMISSIVE_COLOR")
output(mask(sky, veil, "a"), "", "OPACITY")
finish(sky)

# The same debris from below, over the observer's place. How much light it stops and how brightly it glows comes from the model. The single
# streaks at the beginning, which way they fly aside, and the unevenness of the rest are drawn.
#   Much    = the share of daylight that it stops, and how bright it glows, cd/m2
#   Place   = kilometres along the way that it flies and across, from the point above the observer
#   Rate    = how many streaks there are, 0 to 1
#   Ember   = colour and strength of a glow of 1 cd/m2, Through = the light of the Sun that gets through
#   Streaks = how bright a streak is, Clock = seconds
fall = material("M_Fall", blend_mode=u.BlendMode.BLEND_ALPHA_COMPOSITE, shading_model=u.MaterialShadingModel.MSM_UNLIT, two_sided=True)
embers = custom(
    fall,
    NOISE
    + """
float uneven=.45*n.at(float3(Place/110.,1.))+.32*n.at(float3(Place/37.,5.))+.23*n.at(float3(Place/12.,9.));
// It comes in along lines, so the glow is drawn out that way.
float drawn=.6*n.at(float3(Place.x/240.,Place.y/13.,2.+Clock*.02))+.4*n.at(float3(Place.x/90.,Place.y/4.,7.+Clock*.05));
float glow=Much.y*(.25+1.1*uneven*uneven*2.+.7*drawn*drawn);
float3 light=Through.rgb*Much.x*(.65+.7*uneven)+Ember.rgb*glow;
float shoot=0.;
float2 grain=max(fwidth(Place),1e-3);
if(Rate.x>0. && Streaks>.001) for(int k=0;k<4;k++) {
 // One row of cells 5 to 11 km wide above the other. In each cell one of them passes now and then, 7 km further every second.
 float wide=5.+2.*k, tall=130.;
 float turn=(n.hash(float3(k,3.,1.))-.5)*.16;
 float2 q=float2(Place.x+Place.y*turn,Place.y-Place.x*turn);
 float row=floor(q.y/wide), shift=n.hash(float3(row,k,5.))*tall, cell=floor((q.x+shift)/tall);
 float own=n.hash(float3(cell,row,k*7.+1.)), lasts=2.2+2.5*own, beat=(Clock+own*lasts)/lasts, nth=floor(beat), t=(beat-nth)*lasts;
 float3 id=float3(cell+nth*13.,row,k*11.+3.);
 if(n.hash(id)>Rate.x) continue;
 float size=n.hash(id+31.), life=.5+1.3*size;
 float head=15.+60.*n.hash(id+17.)+7.*t*(1.-.18*t/life), behind=head-((q.x+shift)-cell*tall), across=q.y-(row+.25+.5*n.hash(id+7.))*wide;
 float thick=max(.10+.10*size,grain.y*.9);
 float shines=smoothstep(0.,.15,t)*(1.-smoothstep(life*.7,life,t));
 shoot+=shines*(.15+size*size*size*3.)*smoothstep(-grain.x,0.,behind)*exp(-max(behind,0.)/(2.+6.*size))*exp(-across*across/(thick*thick))*saturate(.18/thick);
}
light+=float3(1.,.80,.55)*shoot*Streaks;
return float4(light,Much.x);
""",
    {
        "Much": (coordinates(fall, 0), ""),
        "Place": (coordinates(fall, 1), ""),
        "Rate": (coordinates(fall, 2), ""),
        "Ember": (vector(fall, "Ember"), "RGB"),
        "Through": (vector(fall, "Through"), "RGB"),
        "Streaks": (node(fall, "ScalarParameter", parameter_name="Streaks", default_value=0), ""),
        "Clock": (node(fall, "ScalarParameter", parameter_name="Clock", default_value=0), ""),
    },
)
output(mask(fall, embers, "rgb"), "", "EMISSIVE_COLOR")
output(mask(fall, embers, "a"), "", "OPACITY")
finish(fall)

# The asteroid: dusty and mottled, in colours that suit what it is made of. These are for looks only.
rock = material("M_Rock")
shade = custom(
    rock,
    NOISE
    + """
float3 p=Where;
float g=.5*n.at(p*3.)+.3*n.at(p*9.)+.2*n.at(p*31.);
return float4(lerp(Dark.rgb,Light.rgb,smoothstep(.25,.75,g)),1.);
""",
    {
        "Where": (node(rock, "LocalPosition"), ""),
        "Dark": (node(rock, "VectorParameter", parameter_name="Dark", default_value=u.LinearColor(0.10, 0.092, 0.082, 1)), ""),
        "Light": (node(rock, "VectorParameter", parameter_name="Light", default_value=u.LinearColor(0.36, 0.34, 0.31, 1)), ""),
    },
)
output(mask(rock, shade, "rgb"), "", "BASE_COLOR")
output(node(rock, "ScalarParameter", parameter_name="Rough", default_value=0.95), "", "ROUGHNESS")
output(node(rock, "ScalarParameter", parameter_name="Metal", default_value=0), "", "METALLIC")
output(node(rock, "Constant", r=0.1), "", "SPECULAR")
finish(rock)

# Stars, on a sphere that follows the camera.
stars = material(
    "M_Stars",
    blend_mode=u.BlendMode.BLEND_ADDITIVE,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
shade = custom(
    stars,
    NOISE
    + """
float3 d=-normalize(View)*90.;
float3 id=floor(d);
float pick=n.hash(id+7.);
float size=length(frac(d)-.5-.3*(float3(n.hash(id),n.hash(id+3.),n.hash(id+11.))-.5));
float star=step(.982,pick)*smoothstep(.16,.02,size)*(.15+pow(n.hash(id+23.),6.)*2.5);
return float4(star*Strength*lerp(float3(1.,.86,.7),float3(.75,.85,1.),n.hash(id+31.)),1.);
""",
    {
        "View": (node(stars, "CameraVectorWS"), ""),
        "Strength": (node(stars, "ScalarParameter", parameter_name="Strength", default_value=0), ""),
    },
)
output(mask(stars, shade, "rgb"), "", "EMISSIVE_COLOR")
finish(stars)

# The Moon, on a ball of its true size at its true place. Its map and the heights that give it shadows near the edge of the day are NASA's.
# Its ground sends light back by the law of Lommel and Seeliger, which makes the full Moon look flat and as bright at its edge as in the
# middle. The shadow of the Earth on it follows from where the two stand.
#   Towards = to the Earth, and how far away its middle is, in radii of the Earth
#   North, East = of the Moon, and how large it is, in the same measure
#   Sun = towards it, Strength = of a full Moon straight ahead, Earthlight = the same for what the Earth sends to its dark side
#   Hides = how much of what is behind it one does not see: all at night, nothing by day, when the air in front of it is as bright
luna = material(
    "M_Moon",
    blend_mode=u.BlendMode.BLEND_ALPHA_COMPOSITE,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
)
beside = node(luna, "SceneColor", input_mode=u.MaterialSceneAttributeInputMode.OFFSET_FRACTION, const_input=u.Vector2D(0.012, 0)) # the sky, a degree next to the Sun
shade = custom(
    luna,
    """
float3 n=normalize(Normal), v=normalize(View), s=normalize(Sun);
float3 face=float3(dot(n,Towards.xyz),dot(n,East),dot(n,North.xyz));
float2 uv=float2(atan2(face.y,face.x)/6.2831853+.5,.5-asin(clamp(face.z,-1.,1.))/3.14159265);
float texel=6.2831853/2048., level=max(0.,log2(max(length(fwidth(face)),1e-6)/texel));
float4 map=Texture2DSampleLevel(Moon,MoonSampler,uv,level);
// The slopes of its mountains, from heights in kilometres over 5.3 km to each side at the equator.
#define HIGH(X,Y) (Texture2DSampleLevel(Moon,MoonSampler,uv+float2(X,Y)/float2(2048.,1024.),level).a*20.5)
float wide=max(cos((uv.y-.5)*3.14159265),.15);
float2 slope=float2(HIGH(1.,0.)-HIGH(-1.,0.),HIGH(0.,-1.)-HIGH(0.,1.))/(2.*5.33*float2(wide,1.));
float3 east=normalize(cross(North.xyz,n)), up=cross(n,east);
east*=sign(dot(east,East)*face.x+1e-6);
float3 tilt=normalize(n-slope.x*east-slope.y*up*sign(dot(up,North.xyz)));
float in0=saturate(dot(tilt,s))*smoothstep(-.03,.03,dot(n,s)), out0=max(dot(n,v),.02);
float lit=2.*in0/(max(dot(n,s),0.)+out0+1e-4);
// How much of the Sun the Earth hides from here. What its air bends into the shadow is red.
float3 there=Towards.xyz*Towards.w-n*North.w;
float broad=asin(saturate(1./length(there))), apart=acos(clamp(dot(normalize(there),s),-1.,1.));
float shade=1.-smoothstep(broad-.00465,broad+.00465,apart);
float3 light=lit*(1.-shade)*Strength+lit*shade*Strength*float3(3e-3,6e-4,2e-4)+Earthlight;
// Against the mean of the side that faces us.
float3 c=map.rgb/.224*light;
float covers=max(Hides,smoothstep(.99997,.99999,dot(-v,s)));
return float4(c+Beside*(covers-Hides),covers); // it hides the Sun, but not the bright air in front of it
""",
    {
        "Normal": (node(luna, "VertexNormalWS"), ""),
        "View": (node(luna, "CameraVectorWS"), ""),
        "Moon": (node(luna, "TextureObjectParameter", parameter_name="Moon", texture=moon, sampler_type=KINDS[moon]), ""),
        "Towards": (vector(luna, "Towards"), "RGBA"),
        "North": (vector(luna, "North"), "RGBA"),
        "East": (vector(luna, "East"), "RGB"),
        "Sun": (vector(luna, "Sun"), "RGB"),
        "Strength": (node(luna, "ScalarParameter", parameter_name="Strength", default_value=0), ""),
        "Earthlight": (node(luna, "ScalarParameter", parameter_name="Earthlight", default_value=0), ""),
        "Hides": (node(luna, "ScalarParameter", parameter_name="Hides", default_value=1), ""),
        "Beside": (beside, ""),
    },
)
output(mask(luna, shade, "rgb"), "", "EMISSIVE_COLOR")
output(mask(luna, shade, "a"), "", "OPACITY")
finish(luna)

# Dust and splinters that fly past somebody who stands in a storm, on a ball around the viewer. How thick the dust is, its colour
# and how fast it goes come from the model. Which of it is thicker and where the splinters are is drawn: three layers of streaks
# around the direction of the wind, as long as they blur in a sixtieth of a second.
#   Wind = where it blows to, and the light that is lost in a metre of the dust
#   Moved = how far it has blown, in metres
gale = material(
    "M_Gale",
    blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
    enable_responsive_aa=True,
)
streaks = custom(
    gale,
    NOISE
    + """
float3 v=-normalize(View), w=normalize(Wind.xyz);
float along=dot(v,w);
float3 side=v-along*w, a=normalize(cross(w,float3(0.,0.,1.))), b=cross(w,a);
float off=max(length(side),1e-3), before=0., through=1.;
float2 ring=float2(dot(side,a),dot(side,b))/off;
float3 light=0.;
for(int i=0;i<3;i++) {
 float r=i==0 ? 2.5 : i==1 ? 7. : 18.;
 float s=min(r/off,200.), x=along*s-Moved;
 float gust=.6*n.at(float3(x/(5.+1.5*r),ring*9.+17.*i))+.4*n.at(float3(x/(4.+.8*r),ring*23.+31.*i));
 float body=1.-exp(-Wind.w*(s-before));
 light+=through*body*Tint*(.1+1.8*gust);
 through*=1.-body;
 float bit=.75*smoothstep(.80,.88,n.at(float3(x/(4.+.4*r),ring*38.+53.*i)));
 light+=through*bit*Tint*.15;
 through*=1.-bit;
 before=s;
}
return float4(light/max(1.-through,1e-4),1.-through);
""",
    {
        "View": (node(gale, "CameraVectorWS"), ""),
        "Wind": (vector(gale, "Wind"), "RGBA"),
        "Tint": (vector(gale, "Tint"), "RGB"),
        "Moved": (node(gale, "ScalarParameter", parameter_name="Moved", default_value=0), ""),
    },
)
output(mask(gale, streaks, "rgb"), "", "EMISSIVE_COLOR")
near = node(gale, "DepthFade")
assert lib.connect_material_expressions(mask(gale, streaks, "a"), "", near, "Opacity")
assert lib.connect_material_expressions(node(gale, "Constant", r=400), "", near, "FadeDistance")
output(near, "", "OPACITY")
finish(gale)

# Glare = 1 is a light too bright to look at: a small core and the glare around it, which thins out towards the edge of the ball. It is drawn.
# Additive light. Rim = 0 is brightest in the middle (fireballs); Rim = 1 is brightest at the edge (shells).
# Ribbon = 1 takes colour and fade from the vertices instead (the entry trail). Boil = seconds since a fireball was
# born, or 0 for none. It covers the surface with cells of hot gas and cooler gaps between them, which are drawn: the
# model has one temperature. So is the soft edge where the ball meets the ground.
glow = material(
    "M_Glow",
    blend_mode=u.BlendMode.BLEND_ADDITIVE,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=False,
)
glow_vertex = node(glow, "VertexColor")
meets = node(glow, "DepthFade")
assert lib.connect_material_expressions(node(glow, "ScalarParameter", parameter_name="Soft", default_value=100), "", meets, "FadeDistance")
light = custom(
    glow,
    NOISE
    + """
float facing=saturate(abs(dot(normalize(View),normalize(Up))));
float body=pow(facing,1.6);
float shell=pow(1.-facing,3.5)*smoothstep(0.,.06,facing);
// Shells are drawn in air, so they thin out with altitude at the model's 8 km scale height.
float3 p=Where/100.;
float altitude=length(float3(p.xy,p.z+6371000.))-6371000.;
shell*=exp(-max(0.,altitude)/8000.);
float shape=lerp(body,shell,Rim);
float3 hue=1.;
if(Boil>0.) {
 // Every octave is turned against the last, so that the grid of the noise does not show.
 float3x3 turn=float3x3(0.,.8,.6,-.8,.36,-.48,-.6,-.48,.64);
 float3 q=mul(turn,normalize(Up)*3.1);
 float age=log(Boil);
 q+=1.1*(float3(n.at(q*1.3+age*.7),n.at(q*1.3+31.-age*.6),n.at(q*1.3+57.+age*.5))-.5);
 float churn=0., weight=.5;
 for(int i=0;i<5;i++) {
  churn+=weight*(1.-abs(2.*n.at(q+age*(i%2?-1.:1.)*(1.+.4*i))-1.));
  q=mul(turn,q)*2.13+7.7; weight*=.55;
 }
 float seen=smoothstep(.38,.86,churn);
 shape*=lerp(.22,1.7,seen); hue=lerp(float3(1.,.45,.18),1.,sqrt(seen)); // the gaps are cooler, and so redder
}
shape*=lerp(1.,Meet,step(1e-6,Boil));
float off=sqrt(saturate(1.-facing*facing)); // from the middle, 0 to 1
shape=lerp(shape,exp(-70.*off*off)+.02*pow(1.-off,2.)/(1.+30.*off*off),Glare);
// Only the half that faces this way, brightest in the middle of it.
shape*=lerp(saturate(dot(normalize(Up),Side.xyz)),1.,Side.w);
return float4(Color.rgb*hue*lerp(shape.xxx,Tint*Fade*9.,Ribbon),1.);
""",
    {
        "View": (node(glow, "CameraVectorWS"), ""),
        "Up": (node(glow, "VertexNormalWS"), ""),
        "Where": (node(glow, "WorldPosition"), ""),
        "Tint": (glow_vertex, ""),
        "Fade": (glow_vertex, "A"),
        "Ribbon": (node(glow, "ScalarParameter", parameter_name="Ribbon", default_value=0), ""),
        "Color": (
            node(glow, "VectorParameter", parameter_name="Color", default_value=u.LinearColor(1, 1, 1, 1)),
            "RGBA",
        ),
        "Rim": (node(glow, "ScalarParameter", parameter_name="Rim", default_value=0), ""),
        "Boil": (node(glow, "ScalarParameter", parameter_name="Boil", default_value=0), ""),
        "Meet": (meets, ""),
        "Glare": (node(glow, "ScalarParameter", parameter_name="Glare", default_value=0), ""),
        "Side": (
            node(glow, "VectorParameter", parameter_name="Side", default_value=u.LinearColor(0, 0, 0, 1)),
            "RGBA",
        ),
    },
)
output(mask(glow, light, "rgb"), "", "EMISSIVE_COLOR")
finish(glow)

# Debris sheet. Where it is, how thick, how hot and how much of it is water come from the simulation. That it tears into
# strands and clumps on the way is drawn: they stay on the same piece of the sheet as it flies and stretches. So is the
# light on it.
#   At = direction around the crater (0 to 1), and where that rock lay before, as a share of the crater's radius
dust = material(
    "M_Dust",
    blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
vertex = node(dust, "VertexColor")
sheet = custom(
    dust,
    NOISE
    + """
float2 turn=float2(cos(At.x*6.2831853),sin(At.x*6.2831853));
float from=log(max(At.y,.01));
float strand=.5*n.at(float3(turn*11.,from*2.+20.))+.3*n.at(float3(turn*34.,from*3.+60.))+.2*n.at(float3(turn*110.,from*4.+150.));
float clump=.6*n.at(float3(turn*27.,from*6.+5.))+.4*n.at(float3(turn*70.,from*16.+9.)); // long the way they fly, or they would show as rings
float fold=n.at(float3(turn*4.,from*1.3+33.));
float body=.25*fold+.45*strand+.3*clump-.5;
// The same rock, only spread unevenly. It is thicker by far than the eye can tell.
float deep=(exp(Cover*3.6109)-1.)*exp(9.*body-.4);
// The model stops at the fastest ring, but the rock does not: it ends in rags.
float rags=smoothstep(0.,.55,from-log(max(Inner,.01))-.85*(.86-strand));
deep*=rags*rags;
// Where it comes down it runs out over the ground as dust.
float hides=(1.-exp(-deep))*smoothstep(0.,.25,rags)*smoothstep(0.,.07+.20*fold,log(max(Outer,.01))-from+.03*(clump-.5));
float3 facing=normalize(cross(ddx(Where),ddy(Where)));
facing*=sign(dot(facing,View)+1e-6);
float lit=dot(facing,normalize(Sun))+body*.5;
float3 own=lerp(float3(.33,.27,.20)*(.50+1.4*(body+.5)),float3(.80,.84,.88),Wet);
// Lit in front, or shining through where it is thin. In the shade there is the light of the sky from above and of the ground from below.
float3 light=1.45*float3(.95,.88,.78)*(saturate(lit)+.55*saturate(-lit)*exp(-.6*deep))+lerp(float3(.20,.17,.13),float3(.17,.22,.30),.5+.5*facing.z);
light*=length(Sun);
// The fireball stands around ground zero, Fire.a is how wide it is. It lights the inside of the curtain, and the outside only through the gaps.
float away=max(length(Where),1.), size=min(Fire.a/away,1.);
light+=3.1416*Fire.rgb*size*size*(saturate(dot(facing,-Where/away))+.25*exp(-.25*deep)+.04);
// What stands inside the fireball is lost in its light.
float3 ray=normalize(Where-Eye);
float along=dot(Eye,ray), root=along*along-dot(Eye,Eye)+Fire.a*Fire.a;
if(root>0. && Fire.a>0.) {
 root=sqrt(root);
 hides*=exp(-3.5*saturate(Shines)*max(min(root-along,length(Where-Eye))-max(-along-root,0.),0.)/Fire.a);
}
return float4(own*light+Hot*(.35+2.4*saturate(body+.5)),hides);
""",
    {
        "Where": (node(dust, "WorldPosition"), ""),
        "View": (node(dust, "CameraVectorWS"), ""),
        "At": (coordinates(dust, 0), ""),
        "Hot": (vertex, ""),
        "Cover": (vertex, "A"),
        "Sun": (vector(dust, "SunDirection"), "RGB"),
        "Wet": (node(dust, "ScalarParameter", parameter_name="Wet", default_value=0), ""),
        "Inner": (node(dust, "ScalarParameter", parameter_name="Inner", default_value=0), ""),
        "Outer": (node(dust, "ScalarParameter", parameter_name="Outer", default_value=1), ""),
        "Eye": (node(dust, "CameraPositionWS"), ""),
        "Fire": (vector(dust, "Fire"), "RGBA"),
        "Shines": (node(dust, "ScalarParameter", parameter_name="Shines", default_value=0), ""),
    },
)
output(mask(dust, sheet, "rgb"), "", "EMISSIVE_COLOR")
output(mask(dust, sheet, "a"), "", "OPACITY")
finish(dust)

# The northern and southern lights, inside a sphere around the Earth. Where they are and how strong comes from the model: the
# band between two magnetic latitudes, along the lines of the Earth's magnetic field. The curtains, their folds and rays, their
# colours by height and how they move are drawn.
#   Axis  = towards the magnetic pole in the north, and seconds
#   Day   = towards the Sun. In daylight the lights are far too faint to see
#   Band  = magnetic latitude of the outer edge and of the inner one in radians, how strong, and share of the light that is red
# The folds and the rays of the curtains go by the direction around the magnetic pole alone. So they are worked out once for every picture, as one long
# strip, and M_Aurora looks them up there instead of adding up ten layers of noise at every step. Every row is for another distance from one look to
# the next: what is smaller than that would only flicker.
#   Arc  = the direction in the middle of the strip and how much of the circle is on it, in radians, seconds, and how many columns it has
#   red, green = the folds over the north and over the south, plus a half; blue = the rays
CURVES = """
struct Lights {
 float at(Texture3D t,SamplerState s,float3 p) { float3 i=floor(p), f=p-i; return t.SampleLevel(s,(i+f*f*(3.-2.*f)+.5)/64.,0).r; }
};
Lights a;
#define NOISE_AT(p) a.at(Dice,DiceSampler,p)
float angle=Arc.x+(Spot.x-.5)*Arc.y, row=saturate((Spot.y*32.-.5)/31.), columns=Arc.w/Arc.y;
float2 turn=float2(cos(angle),sin(angle)), folds=.5;
float aside=8.*exp2(9.344*row), size=5200., amount=.085;
float3 q=float3(turn*1.5,Arc.z*.004), south=q+float3(0,0,40);
for(int k=0;k<6;k++) {
 folds+=amount*smoothstep(1.,3.,size/aside)*(float2(NOISE_AT(q),NOISE_AT(south))-.5);
 q=float3(q.xy*2.9,q.z*1.9+7.); south=float3(south.xy*2.9,south.z*1.9+7.); size/=2.9; amount*=.47;
}
float rays=1., fine=.7*exp2(6.73*row), cells=70.;
float3 w=float3(turn*cells,Arc.z*.05);
for(int j=0;j<4;j++) {
 rays*=lerp(1.,.3+1.4*NOISE_AT(w),smoothstep(.7,2.5,fine)*saturate(columns/cells-1.));
 w=float3(w.xy*3.1,w.z*1.6+3.); fine/=3.1; cells*=3.1;
}
return float3(folds,rays);
"""
curves = material("M_Curves", shading_model=u.MaterialShadingModel.MSM_UNLIT)
output(
    custom(
        curves,
        CURVES,
        {
            "Dice": volume(curves, "Dice"),
            "Arc": (vector(curves, "Arc"), "RGBA"),
            "Spot": (node(curves, "TextureCoordinate"), ""),
        },
        u.CustomMaterialOutputType.CMOT_FLOAT3,
    ),
    "",
    "EMISSIVE_COLOR",
)
finish(curves)
AURORA = """
struct Lights {
 float at(Texture3D t,SamplerState s,float3 p) { float3 i=floor(p), f=p-i; return t.SampleLevel(s,(i+f*f*(3.-2.*f)+.5)/64.,0).r; }
};
Lights a;
#define NOISE_AT(p) a.at(Dice,DiceSampler,p)
const float Re=6371., low=94., high=430.;
float3 ray=normalize(Where-Eye), o=Eye*1e-5+float3(0,0,Re), pole=normalize(Axis.xyz);
float3 ex=normalize(cross(pole,abs(pole.z)<.9 ? float3(0,0,1) : float3(0,1,0))), ey=cross(pole,ex);
float b=dot(o,ray), c=dot(o,o), top=b*b-c+(Re+high)*(Re+high);
if(top<=0.) return 0.;
top=sqrt(top);
float from=max(-b-top,0.), to=min(-b+top,length(Where-Eye)*1e-5*SceneZ/max(PixelZ,1.));
if(to<=from) return 0.;
float od=dot(o,Day.xyz), rd=dot(ray,Day.xyz);
if(min(od+rd*from,od+rd*to)>.02*(Re+high)) return 0.; // all of it is in daylight
// Below the lights there is nothing to look at: up to there, and on from where the line of sight comes out again. Where it stays above, the
// two parts meet at its lowest point.
float floor2=b*b-c+(Re+low)*(Re+low), ground=b*b-c+Re*Re, gapA=clamp(-b,from,to), gapB=gapA;
if(floor2>0.) { gapA=clamp(-b-sqrt(floor2),from,to); gapB=clamp(-b+sqrt(floor2),from,to); }
if(ground>0. && -b-sqrt(ground)>0.) to=gapB=gapA;
float partA=gapA-from, partB=to-gapB;
if(partA+partB<=0.) return 0.;
// Shorter steps low down, where the lights are brightest and have an edge.
float steps=round(clamp(52./Strides,30.,90.)), stepsA=round(clamp(steps*partA/(partA+partB),partA>0. ? 1. : 0.,partB>0. ? steps-1. : steps));
float grain=frac(52.9829189*frac(dot(Parameters.SvPosition.xy,float2(.06711056,.00583715)))+.618034*View.StateFrameIndexMod8);
float2 along0=float2(dot(o,ex),dot(o,ey)), along1=float2(dot(ray,ex),dot(ray,ey));
float oz=dot(o,pole), rz=dot(ray,pole), sideways=abs(dot(ray,cross(pole,o)));
float2 edges=cos(float2(max(0.,Band.x-.045),min(1.5707963,Band.y+.053))); edges*=edges;
float3 light=0.;
float before=0., beforeAll=0., last=from, pixel=length(ddx(ray)); bool first=true, inA=true;
for(float i=0.;i<=steps;i++) {
 float look=clamp(i-1.+grain,0.,steps), s;
 if(look<stepsA) s=gapA-partA*pow(1.-look/stepsA,1.6);
 else {
  if(inA) { inA=false; first=true; }
  s=gapB+partB*pow((look-stepsA)/max(steps-stepsA,1.),1.6);
 }
 float stride=s-last;
 last=s;
 float r=sqrt(c+s*(2.*b+s)), h=r-Re, up=(oz+rz*s)/r, day=(od+rd*s)/r;
 // The foot of the field line through this point, as the square of the cosine of its latitude first.
 float cos2=saturate((1.-up*up)*Re/r);
 // Nothing to be seen by day, nor far outside the band. The folds move its edges by .032 at most.
 if(h<low-.5 || day>.02 || cos2>edges.x || cos2<edges.y) { first=true; continue; }
 float cosFoot=sqrt(cos2), foot=acos(cosFoot);
 float2 turn=normalize(along0+along1*s);
 // How far it is from one look to the next, going around the pole. Anything smaller than that would only flicker.
 float aside=stride*sideways/r/max(sqrt(1.-up*up),.05)+pixel*s+.5, along=atan2(turn.y,turn.x)-Arc.x;
 along=.5+(along-6.2831853*round(along/6.2831853))/Arc.y;
 float2 folds=Curves.SampleLevel(CurvesSampler,float2(along,(.5+31.*saturate(log2(aside/8.)/9.344))/32.),0).rg;
 float fold=(up>0. ? folds.x : folds.y)-.5;
 // Curtains at uneven distances, and each of them brighter in some places than in others.
 float x=(foot+fold)/.034, where1=x+.32*sin(2.1*x+1.)+.2*sin(4.7*x), across=where1-before, which=floor(first ? where1 : .5*(where1+before));
 // Adds up curtains that stand 1 apart.
 float inside=tanh((frac(where1)-.5)/.11), all=floor(where1)+.5+.5*inside;
 float curtain=first ? 1. : abs(across)>1e-3 ? (all-beforeAll)/across : .5/.11*(1.-inside*inside);
 before=where1; beforeAll=all;
 if(first) { first=false; continue; }
 float band=smoothstep(Band.x-.012,Band.x+.035,foot+.4*fold)*(1.-smoothstep(Band.y-.07,Band.y+.02,foot+.4*fold));
 band*=1.-smoothstep(-.17,.02,day);
 if(band<=0.) continue;
 float patchy=.10+2.6*pow(smoothstep(.30,.85,NOISE_AT(float3(turn*2.4,which*.73))),1.6);
 float wide=.25+1.3*smoothstep(.25,.8,NOISE_AT(float3(turn*1.3+9.,foot*3.)));
 float fine=2.*3.14159*Re*cosFoot/70./6.;
 float stripes=Curves.SampleLevel(CurvesSampler,float2(along,(.5+31.*saturate(log2(fine/aside/.7)/6.73))/32.),0).b;
 float inward=smoothstep(Band.x,Band.x+.09,foot);
 float green=smoothstep(96.,108.,h)*exp(-max(0.,h-112.)/(20.+18.*stripes))*lerp(.15,1.,inward);
 float red=.5*smoothstep(150.,250.,h)*exp(-max(0.,h-270.)/75.)*Band.w;
 float pink=exp(-(h-97.)*(h-97.)/18.)*inward*saturate(Band.z-.5);
 light+=stride*band*wide*(.05+.95*curtain*patchy)*stripes*(green*float3(.10,1.,.22)+red*float3(1.,.05,.07)*(.6+.4*stripes)+pink*float3(.9,.22,.8));
}
light*=Band.z*Strength/200.;
// The brightest places keep their colour. Without this they would all turn white.
float most=max(light.r,max(light.g,light.b));
return float4(light*(1.-exp(-most/.55))*.55/max(most,1e-5),1.);
"""
aurora = material(
    "M_Aurora",
    blend_mode=u.BlendMode.BLEND_ADDITIVE,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    disable_depth_test=True,  # it ends where something is in front
)
seen = custom(
    aurora,
    AURORA,
    {
        "Dice": volume(aurora, "Dice"),  # random numbers from 0 to 1, 64 along each side
        "Curves": (node(aurora, "TextureObjectParameter", parameter_name="Curves", texture=borders, sampler_type=KINDS[borders]), ""),  # see M_Curves
        "Arc": (vector(aurora, "Arc"), "RGBA"),
        "Strides": (node(aurora, "ScalarParameter", parameter_name="Strides", default_value=1), ""),
        "Axis": (vector(aurora, "Axis"), "RGBA"),
        "Band": (vector(aurora, "Band"), "RGBA"),
        "Day": (vector(aurora, "Day"), ""),
        "Strength": (node(aurora, "ScalarParameter", parameter_name="Strength", default_value=1), ""),
        "Where": (node(aurora, "WorldPosition"), ""),
        "Eye": (node(aurora, "CameraPositionWS"), ""),
        "SceneZ": (node(aurora, "SceneDepth"), ""),
        "PixelZ": (node(aurora, "PixelDepth"), ""),
    },
)
output(mask(aurora, seen, "rgb"), "", "EMISSIVE_COLOR")
finish(aurora)

# The ash of a volcano that drifts with the winds, and later the haze that the sulphur makes, as a sheet high above the
# ground. How much of both there is comes from the model. That the ash is uneven is drawn, on a scale that grows with the
# cloud, and so are the colours.
#   vertex colour = share of the light that the ash stops, as alpha, and the haze, as red. Green is how many times one more
#                   than how deep the ash is has to be halved, as a share of 16, for where that is a lot
#   Spread = radius of the cloud in metres
#   Below  = 1 when seen from underneath
#   Hole   = how many metres the column over the volcano is wide where it breaks through the sheet, 0 if it does not
ash = material(
    "M_Ash",
    blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
vertex = node(ash, "VertexColor")
sheet = custom(
    ash,
    NOISE
    + """
float3 p=Where/100., out3=float3(p.xy,p.z+6371000.), up=normalize(out3);
float pixel=max(length(fwidth(p))*.6,1.);
if(Stops<=1e-4 && Cover.r<=1e-4) return 0.;
float grain=0., deep=0.;
if(Stops>1e-4) {
 float3 q=p/max(Spread,2000.)*5.;
 q+=1.3*(float3(n.at(q*.7+3.),n.at(q*.7+19.),n.at(q*.7+37.))-.5);
 float weight=0., share=.5, size=max(Spread,2000.)/5.;
 for(int k=0;k<7 && size>pixel;k++) {
  float seen=smoothstep(1.,4.,size/pixel);
  grain+=share*seen*(1.-abs(2.*n.at(q+k*7.7)-1.)); weight+=share*seen;
  q=q.yzx*2.17+1.3; size/=2.17; share*=.62;
 }
 grain=weight>0. ? grain/weight-.5 : 0.;
 deep=lerp(-log(1.-min(Stops,.99)),exp2(16.*Cover.g)-1.,smoothstep(.8,.95,Stops));
 deep*=exp(2.6*grain*exp(-.25*deep));
}
float haze=-log(1.-min(Cover.r,.996));
float all=deep+haze, hides=1.-exp(-all);
if(Hole>0.) hides*=lerp(smoothstep(.6,1.4,length(p.xy)/Hole),1.,Below);
float high=dot(up,normalize(Sun)), day=smoothstep(-.06,.25,high)*length(Sun);
float3 own=lerp(float3(.88,.90,.92),float3(.43,.37,.31)*(1.+.5*grain),deep/max(all,1e-4));
float3 light=1.45*float3(.95,.88,.78)*day*saturate(.25+high)+float3(.16,.22,.32)*day+.004;
// What gets through to the underside: as deep in a cloud whose grains swallow a little at every bounce. See M_Cloud.
float under=max(2./(2.+.2*deep)*exp(-.21*deep),.3*Aside);
return float4(own*light*lerp(1.,under,Below),hides);
""",
    {
        "Where": (node(ash, "WorldPosition"), ""),
        "Cover": (vertex, ""),
        "Stops": (vertex, "A"),
        "Sun": (vector(ash, "SunDirection"), "RGB"),
        "Spread": (node(ash, "ScalarParameter", parameter_name="Spread", default_value=1e5), ""),
        "Below": (node(ash, "ScalarParameter", parameter_name="Below", default_value=0), ""),
        "Hole": (node(ash, "ScalarParameter", parameter_name="Hole", default_value=0), ""),
        "Aside": (node(ash, "ScalarParameter", parameter_name="Aside", default_value=0), ""),
    },
)
output(mask(ash, sheet, "rgb"), "", "EMISSIVE_COLOR")
output(mask(ash, sheet, "a"), "", "OPACITY")
finish(ash)

# The clouds of the weather, as a layer that is looked through step by step from below, on a ball around the viewer. How many there are is set by
# the user. Their shapes are drawn. Their light goes by how much of it a cloud lets through and sends back.
#   Up       = up, and how high the eye is above the ground in metres
#   North    = north, and the share of the sky that they cover
#   Sunwards = towards the Sun, and from how far away on they are drawn here, in metres
#   Sunlight = its strength up there, and up to how far away
#   Lampwards = towards the fireball or the Moon, and 1 if all is grey
#   Lamplight = its strength, and how far the wind has carried them, in metres
#   Skylight = the light of the sky, and how much longer than usual the steps are
#   Billows  = numbers in the shape of clouds. See ImpactSky.cpp
WEATHER = """
struct Weather {
 float share, grey, low, invTall, drift, coverMax;
 float3 at(Texture3D<float4> t, SamplerState s, float3 p) { return t.SampleLevel(s,p,0).rgb; }
 // How thick they are here, 0 to 1. The place is in metres from the viewer, north, east and up from the ground.
 float dense(Texture3D<float4> t, SamplerState s, float3 p, float biteFade) {
  float h=(p.z-low)*invTall;
  if(h<=0. || h>=1.) return 0.;
  p.y-=drift;
  float r=at(t,s,p*(1./9000.)+float3(0.,0.,.37)).r;
  // Flat below, round above.
  float body=grey>.5 ? smoothstep(0.,.3,h-.5*(1.-r))*(1.-smoothstep(.6,1.,h)) : smoothstep(0.,.07,h)*(1.-.9*h*h);
  if(r*body<=1.-coverMax) return 0.;
  float cover=grey>=.99 ? 1.25*share : lerp(share+.55*(at(t,s,float3(p.xy*(1./41000.)+float2(.3,.7),.21)).r-.5),1.25*share,grey);
  float d=saturate((r*body-(1.-cover))/max(cover,.05));
  if(d<=0.) return 0.;
  if(biteFade<=0.) return min(1.,2.*d);
  float bite=.40*(1.-at(t,s,p*(1./1300.)+float3(.1,.6,0.)).g)*biteFade;
  return min(1.,2.*saturate((d-bite)/(1.-bite)));
 }
};
Weather w; w.share=North.a; w.grey=Lampwards.a; w.low=lerp(1100.,900.,w.grey); float tall=lerp(1500.,700.,w.grey); w.invTall=1./tall; w.drift=Lamplight.a; w.coverMax=lerp(w.share+.275,1.25*w.share,w.grey);
float3 ray=normalize(Where), east=cross(Up.rgb,North.rgb);
float3 d=float3(dot(ray,North.rgb),dot(ray,east),dot(ray,Up.rgb)), sun=float3(dot(Sunwards.rgb,North.rgb),dot(Sunwards.rgb,east),dot(Sunwards.rgb,Up.rgb)), lamp=float3(dot(Lampwards.rgb,North.rgb),dot(Lampwards.rgb,east),dot(Lampwards.rgb,Up.rgb));
// To the heights at which they begin and end, on a round Earth.
const float Re=6371000.;
float b=(Re+Up.a)*d.z;
float2 c=float2(w.low-Up.a,w.low+tall-Up.a); c*=2.*Re+c+2.*Up.a;
float2 to=c/(b+sqrt(b*b+c));
if(d.z<-.03 || to.x>=Sunlight.a || to.x<Sunwards.a) return 0.;
to.y=min(to.y,to.x+16000.);
int steps=int(24./clamp(Skylight.a,1.,2.));
float grain=frac(52.9829189*frac(dot(Parameters.SvPosition.xy,float2(.06711056,.00583715)))+.618034*View.StateFrameIndexMod8);
float stride=(to.y-to.x)/steps, through=1.;
// Drops scatter mostly forwards: Henyey & Greenstein (1941).
float2 ahead=float2(dot(d,sun),dot(d,lamp)), ring=.36/(12.566*pow(max(1.64-1.6*ahead,1e-3),1.5));
bool sunLit=max(Sunlight.r,Sunlight.g)>.002, two=max(Lamplight.r,Lamplight.g)>.002;
float curve=(1.-d.z*d.z)/(2.*Re);
float3 light=0.;
for(int i=0;i<steps;i++) {
 float t=to.x+stride*(i+grain);
 float3 p=float3(d.xy*t,Up.a+d.z*t+t*t*curve);
 float biteFade=1.-smoothstep(15000.,60000.,t);
 float n=w.dense(Billows,BillowsSampler,p,biteFade);
 if(n<=.003) continue;
 float h=saturate((p.z-w.low)*w.invTall);
 float2 deep=0.;
 if(w.grey>.5) {
  float r=w.at(Billows,BillowsSampler,float3((p.xy-float2(0.,w.drift))*(1./5200.)+float2(.5,.2),.6)).r, r2=w.at(Billows,BillowsSampler,float3((p.xy-float2(0.,w.drift))*(1./1900.)+float2(.5,.2),.1)).r;
  deep=.04*(1.-h)*tall*(.35+1.6*r*r*(.6+.8*r2));
  // A lamp below them, or far off to the side, shines on their underside.
  deep.y*=smoothstep(.02,.30,lamp.z);
 }
 else {
  if(sunLit) deep.x=.04*(130.*w.dense(Billows,BillowsSampler,p+sun*70.,biteFade)+200.*w.dense(Billows,BillowsSampler,p+sun*200.,biteFade)+420.*w.dense(Billows,BillowsSampler,p+sun*480.,biteFade));
  if(two) deep.y=.04*(200.*w.dense(Billows,BillowsSampler,p+lamp*100.,biteFade)+500.*w.dense(Billows,BillowsSampler,p+lamp*350.,biteFade));
 }
 // What bounces about in a cloud gets through by 1/(1+.75(1-g) deep), and as much as that is missing comes back: two streams, g=.85.
 float3 here=Skylight.rgb*((.18+.82*h)/3.1416);
 if(sunLit) {
  float gx=.27/(1.+.1125*deep.x)+.5*ring.x*exp(-deep.x)+.06*exp(-.25*deep.x);
  if(w.grey>.5) gx*=1.6*max(sun.z,.03);
  here+=Sunlight.rgb*gx;
 }
 if(two) {
  float gy=.27/(1.+.1125*deep.y)+.5*ring.y*exp(-deep.y)+.06*exp(-.25*deep.y);
  here+=Lamplight.rgb*gy;
 }
 float stop=1.-exp(-.04*n*stride);
 light+=here*(through*stop);
 through*=1.-stop;
 if(through<.02) break;
}
through=saturate((through-.02)/.98);
// A grey sky is three times as bright overhead as at the horizon: Moon & Spencer (1942). Others sink into the haze far away.
float clear=w.grey>.5 ? 1. : exp(-to.x/45000.);
light*=w.grey>.5 ? .5*(1.+2.*max(d.z,0.)) : clear;
return float4(light,(1.-through)*clear);
"""
weather = material("M_Weather", blend_mode=u.BlendMode.BLEND_ALPHA_COMPOSITE, shading_model=u.MaterialShadingModel.MSM_UNLIT)
layer = custom(
    weather,
    WEATHER,
    {
        "Where": (node(weather, "WorldPosition", world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), ""),
        "Billows": volume(weather, "Billows"),
        **{name: (vector(weather, name), "RGBA") for name in ("Up", "North", "Sunwards", "Sunlight", "Lampwards", "Lamplight", "Skylight")},
    },
)
output(mask(weather, layer, "rgb"), "", "EMISSIVE_COLOR")
output(mask(weather, layer, "a"), "", "OPACITY")
finish(weather)

# Houses around the observer, and what else there is in a town. How many of them fall, when, which way, and how much ash lies on them comes from the model.
# Which ones, and how they come down, is drawn.
#   Off    = where this point is from the middle of its house or tree, in metres. X is north and Y is east
#   High   = its height, and that of the whole thing
#   Luck   = two numbers from 0 to 1 for each house or tree. The first says how much it takes to bring it down.
#            For streets: how far across (-1 to 1) and how many metres along
#   Kind   = 0 walls, 1 roofs, 4 streets, 5 fields, 6 cars, 7 water. Then the piece of the house, with 100 more for
#            a strong one, or the kind of street
#   Wall   = which way the wall or roof faces
#   AxisX, AxisY, AxisZ = the axes of the mesh in the world
#   Blow   = the way the blast goes, seconds since it got to the observer, and how long it takes for a metre
#   Fall   = shares of houses and trees that fall, how far the pieces are carried away, how charred they are
#   Load   = how much of everything ash covers, the share of roofs that fall in, and metres and hertz of the shaking
#   Clock  = seconds for the shaking, over how many of them things fall, the share of strong houses that fall, and that of lit windows
#   Fire   = the way to the fireball, and how white with snow everything is
#   Rings  = whether this is a town around ground zero (0 or 1), how far Falls reaches in metres, and seconds since the start
#   Falls  = by the distance from ground zero, above: the shares of houses, strong ones and trees that fall, and when the blast is there; below:
#            how far the pieces are carried away (2 = all is gone), how charred things are, and the shares of broken windows and of houses on fire
#   Harm   = the share of windows that the blast breaks, the share of houses that are on fire, how bright the street is below a lamp, and how
#            bright lit windows are against how they look at night
FATE = """
struct Fate {
 float hash(float n) { return frac(sin(n)*43758.5453); }
 float when(float2 base,float2 luck,float4 blow,float4 clock) { return blow.z-dot(base,blow.xy)*blow.w-luck.y*clock.y; }
 float share(float2 kind,float4 fall,float4 clock) { return kind.y>99.5 ? clock.z : fall.x; }
 // How far it has come down, 0 to 1. The bigger, the longer it takes.
 float house(float2 base,float2 luck,float4 blow,float share,float4 clock,float tall) {
  return luck.x<share ? smoothstep(0.,(.5+.6*luck.y)*sqrt(max(tall,4.)/6.),when(base,luck,blow,clock)-.15*luck.y) : 0.; }
 // Patches of about one unit across, from 0 to 1.
 float patch(float2 p) {
  float2 i=floor(p), f=p-i; f=f*f*(3.-2.*f);
  float a=hash(dot(i,float2(7.13,31.7))), b=hash(dot(i+float2(1.,0.),float2(7.13,31.7))), c=hash(dot(i+float2(0.,1.),float2(7.13,31.7))), d=hash(dot(i+1.,float2(7.13,31.7)));
  return lerp(lerp(a,b,f.x),lerp(c,d,f.x),f.y); }
 float tree(float2 base,float2 luck,float4 blow,float4 fall,float4 clock) { float k=luck.x<fall.y ? smoothstep(0.,1.+.9*luck.y,when(base,luck,blow,clock)-.2*luck.y) : 0.; return k*k; }
};
Fate fate;
float2 base=At.xy/100.-Off;
// A whole town around ground zero is too large for one fate: there everything goes by the distance from the middle.
bool gone=false;
if(Rings.x>.5) {
 float far0=length(base), u0=(min(far0/Rings.y,1.)*255.+.5)/256.;
 float4 falls0=Falls.SampleLevel(View.MaterialTextureBilinearClampedSampler,float2(u0,.25),0.), falls1=Falls.SampleLevel(View.MaterialTextureBilinearClampedSampler,float2(u0,.75),0.);
 Blow=float4(base/max(far0,1.),Rings.z-falls0.w,0.);
 Fall=float4(falls0.xz,falls1.xy);
 Clock.z=falls0.y;
 Harm.xy=falls1.zw;
 Fire.xy=-Blow.xy;
 gone=Fall.z>1.5 && Blow.z>0.;
}
"""
houses = material("M_Houses", two_sided=True, tangent_space_normal=False)
given = {
    "At": (node(houses, "LocalPosition"), ""),
    **{name: (coordinates(houses, i), "") for i, name in enumerate(("Off", "High", "Luck", "Kind"))},
    **{name: (vector(houses, name), "RGBA") for name in ("Blow", "Fall", "Load", "Clock", "Harm", "Rings")},
    "Falls": (node(houses, "TextureObjectParameter", parameter_name="Falls", texture=borders, sampler_type=KINDS[borders]), ""),
    **{name: (vector(houses, name), "RGB") for name in ("AxisX", "AxisY", "AxisZ", "Fire")},
}
moved = custom(
    houses,
    FATE
    + """
if(gone) return -AxisZ*6000.;
if(Kind.x>3.5 && Kind.x<5.5 || Kind.x>6.5) {
 if(Fall.z>.95 && Blow.z>0.) return -AxisZ*6000.; // gone with the ground
 // The ground of a slope is made of larger pieces than streets and fields, and would come through them. A little nearer to the eye on the same
 // line they look the same and win. Water more so than the grass beside it, and streets more than both.
 return -Seen*Near*(.7+3.*min(High.x,.15));
}
float3 p=float3(Off,High.x), q=p;
float after=fate.when(base,Luck,Blow,Clock);
float2 to=Blow.xy;
float2 any=float2(cos(6.283*Luck.y),sin(6.283*Luck.y));
if(Kind.x>5.5) {
 // Cars are only carried off by what sweeps away houses.
 float k=smoothstep(0.,1.5,after)*Fall.z;
 float a=6.283*k*(1.+2.*Luck.y);
 float along=dot(p.xy,to);
 q=float3(p.xy-along*to+to*(along*cos(a)+(p.z-.7)*sin(a)+k*60.*(.4+Luck.y)),max((p.z-.7)*cos(a)-along*sin(a)+.7+3.*sin(3.14159*k),.05));
} else {
 float share=fate.share(Kind,Fall,Clock), k=fate.house(base,Luck,Blow,share,Clock,High.y);
 float piece=fate.hash(Luck.x*71.3+Luck.y*13.7+frac(Kind.y/100.)*317.), other=fate.hash(piece*57.1+1.3);
 float2 face=float2(dot(Wall,AxisX),dot(Wall,AxisY));
 float2 along=dot(to,to)>.5 ? to : any;
 float2 push=along*(.5+1.3*Luck.y+30.*Fall.z*other)*k+(float2(piece,other)-.5)*k*(1.4+14.*Fall.z);
 float tall=smoothstep(10.,14.,High.y);
 if(Kind.x<.5) {
  // A wall falls over its foot, the way the blast goes, or to either side if it stands along that way. High ones sink into a heap.
  float s=dot(face,along);
  s=abs(s)>.35 ? sign(s) : (piece<.5 ? -1. : 1.);
  float tilt=(1.1+.44*other)*k*k*(1.-tall);
  q=float3(p.xy+face*s*p.z*sin(tilt),p.z*cos(tilt)*lerp(1.,.10+.16*piece,k*tall)+.12*k);
  q.xy+=push;
 } else {
  q.z=lerp(p.z,min(p.z,(.07+.15*piece)*p.z+.3+.05*dot(Off,any)),k);
  q.xy+=push*1.5+Off*.16*k;
  // Houses that only just stand have lost part of their roof.
  if(k<=0. && after>0. && Luck.x<share+.25*sqrt(share)*step(.004,share) && piece<.55) q.z-=(.6+1.6*other)*smoothstep(0.,.8,after);
  if(Luck.x<Load.y) q.z=lerp(q.z,q.z*(.35+.2*piece),1.-k); // under the ash
 }
}
float sway=Kind.x>5.5 ? 0. : sin(6.2832*(Load.w*Clock.x+Luck.y))*Load.z*.10*min(p.z,30.);
q.xy+=any*clamp(sway,-3.,3.);
q-=float3(Off,High.x);
return (AxisX*q.x+AxisY*q.y+AxisZ*q.z)*100.;
""",
    {
        **given,
        "Wall": (node(houses, "VertexNormalWS"), ""),
        "Seen": (node(houses, "WorldPosition", world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE_NO_OFFSETS), ""),
        "Near": (node(houses, "ScalarParameter", parameter_name="Near", default_value=0), ""),
    },
    u.CustomMaterialOutputType.CMOT_FLOAT3,
)
output(moved, "", "WORLD_POSITION_OFFSET")
near = node(houses, "WorldPosition", world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
# Flat pieces, whichever way they lie.
normal = custom(
    houses,
    FATE
    + """
float3 n=normalize(cross(ddy(P),ddx(P))+1e-12);
n=dot(n,P)>0. ? -n : n;
if(Kind.x>3.5 && Kind.x<5.5) return normalize(Round); // as round as the land they lie on
return n;
""",
    {**given, "P": (near, ""), "Round": (node(houses, "VertexNormalWS"), "")},
    u.CustomMaterialOutputType.CMOT_FLOAT3,
)
output(normal, "", "NORMAL")
look = custom(
    houses,
    FATE
    + """
float3 world=Where/100.;
float pixel=max(min(length(ddx(world)),length(ddy(world))),1e-4), leaves=Edge.y>0. ? smoothstep(Edge.x,Edge.y,length(base)) : 0.;
float3 c=pow(Paint.rgb,2.2), shine=0.;
float rough=Kind.x>6.5 ? .12 : Kind.x>5.5 ? .45 : .9;
float up=dot(N,AxisZ);
float2 side=float2(dot(N,AxisX),dot(N,AxisY));
if(Kind.x<1.5) {
 float share=fate.share(Kind,Fall,Clock), k=fate.house(base,Luck,Blow,share,Clock,High.y);
 // Those that still stand are the worse for it the closer they came to falling.
 float hit=fate.when(base,Luck,Blow,float4(0.,0.,0.,0.))>0. ? 1. : 0., torn=hit*(1.-k)*smoothstep(.12,1.,share/max(Luck.x,.01));
 c=lerp(c,float3(.27,.24,.205),.55*hit*saturate(1.4*max(Fall.x,share))); // dust
 if(Kind.x<.5) {
  // Windows, a storey at a time.
  float2 mine=floor(64.*Luck+.5); // the same all over the house. Tiny differences would light every spot of a window on its own
  float kind=fate.hash(mine.x*3.1+mine.y*.7), big=Kind.y>99.5 ? 1. : 0.;
  float2 wall=float2(dot(Off,float2(-side.y,side.x))/max(length(side),.01)/lerp(2.4,3.2,kind)+.5,(High.x-.2)/2.9);
  float2 in1=abs(frac(wall)-.5), one=floor(wall);
  float2 soft=fwidth(wall)+.012;
  // Tall windows, square ones, and in some of the bigger houses bands of glass all along a storey.
  float2 half1=big*step(.62,kind)>.5 ? float2(.46,.25) : float2(lerp(.15,.24,fate.hash(kind*31.)),lerp(.22,.29,fate.hash(kind*57.)));
  // Shops on the ground in half of the bigger houses.
  float shop=big*step(fate.hash(kind*83.),.5)*step(one.y,.5)*step(6.,High.y);
  half1=lerp(half1,float2(.43,.33),shop);
  float far1=saturate(max(soft.x,soft.y)*2.2-.35); // too far away to be told apart
  float4 edge=float4(saturate((half1-in1)/soft+.5),saturate((half1+float2(.035,.03)-in1)/soft+.5));
  float top=big>.5 ? 1.2 : .6, glass=lerp(edge.x*edge.y,4.*half1.x*half1.y,far1)*step(High.x,High.y-top), frame=saturate(edge.z*edge.w*step(High.x,High.y-top)*(1.-far1)-glass);
  float bar=(1.-saturate((abs(frac(wall.x)-.5)-.008)/soft.x+.5))*(1.-far1); // down the middle
  // A slab at each floor, dirt below the edges, and a darker ground floor.
  c*=1.-.10*(1.-saturate((.47-in1.y)/soft.y+.5))*(1.-far1);
  c*=.96+.05*fate.hash(one.y*3.7+mine.x);
  // Plaster that has aged: in patches, in streaks below the edge of the roof, and dark near the ground.
  float2 age=wall+17.*mine;
  c*=.82+.30*fate.patch(age*float2(.23,.31))+.08*fate.patch(age*float2(1.7,1.9))*(1.-far1);
  c*=1.-.16*(1.-far1)*smoothstep(.55,.95,fate.patch(age*float2(3.1,.22)))*saturate(High.x/max(High.y,1.));
  c*=lerp(.66,1.,saturate(High.x/3.5));
  // Shutters beside the windows of some of the smaller houses, and balconies along some of the bigger ones.
  float shut=(1.-big)*step(.5,fate.hash(kind*19.))*(1.-far1)*(1.-k)*step(High.x,High.y-top)*saturate((half1.y-in1.y)/soft.y+.5)*saturate((in1.x-half1.x)/soft.x+.5)*saturate((half1.x*1.9-in1.x)/soft.x+.5);
  float paint=fate.hash(kind*47.);
  float3 wood=paint<.3 ? float3(.055,.11,.075) : paint<.55 ? float3(.10,.16,.21) : paint<.8 ? float3(.19,.09,.05) : float3(.50,.49,.45);
  c=lerp(c,wood*(.8+.4*step(.5,frac(wall.y*18.))*saturate(.03/soft.y)),shut*.92);
  float ledge=big*step(kind,.62)*step(.45,fate.hash(kind*29.))*(1.-shop)*step(.5,one.y)*step(High.x,High.y-top)*(1.-k);
  float rail=saturate((-.19-(frac(wall.y)-.5))/soft.y+.5), slab1=saturate((-.44-(frac(wall.y)-.5))/soft.y+.5);
  c=lerp(c,big*step(.62,kind)>.5 ? c*.8 : saturate(c*1.25+.05),frame*(1.-k));
  // The blast gets to each at its own moment. What stays are splinters along the frame, and a dark room.
  float dice=fate.hash(dot(one,float2(9.7,23.1))+mine.x*2.3+mine.y*5.1);
  float broken=hit>0. ? step(dice,Harm.x) : 0.;
  float2 in2=(frac(wall)-.5)/half1; // -1 to 1 in the window
  float left=0.;
  if(broken>0.) {
   float round1=atan2(in2.y,in2.x)*3.8197, hole=.38+.45*abs(frac(round1+dice*7.)-.5)+.35*fate.hash(floor(round1+dice*7.)+dice*91.);
   left=smoothstep(-.03,.03,max(abs(in2.x),abs(in2.y))-hole);
  }
  float pane=lerp(1.-.4*broken*step(.5,far1),lerp(1.,left,broken),1.-far1)*glass*(1.-k);
  float3 room=lerp(float3(.012,.011,.010),float3(.05,.055,.065),1.-broken*(1.-left));
  // Curtains and blinds behind some of them.
  float blind=step(.55,fate.hash(dice*13.7))*step(frac(wall.y)*.8+.1,fate.hash(dice*29.3))*(1.-broken);
  room=lerp(room,float3(.30,.28,.25)*(.6+.6*fate.hash(dice*5.)),.55*blind);
  c=lerp(c,lerp(room,float3(.55,.55,.53),bar*(1.-broken)*step(kind,.62)*.8),glass*(1.-k)*.94);
  // The rail in front of a window: bars close by, a grey band from further off. Below it is the edge of the floor.
  float bars=lerp(saturate((.18-abs(frac(wall.x*16.)-.5))/(soft.x*16.)+.5),.36,saturate(soft.x*16.-.5));
  c=lerp(c,paint<.5 ? float3(.05,.052,.055) : float3(.42,.41,.39),ledge*rail*(paint<.5 ? bars : .85)*(1.-far1)*(1.-slab1));
  c=lerp(c,float3(.40,.39,.36),ledge*slab1*(1.-far1)*.8);
  glass*=1.-ledge*rail*(paint<.5 ? bars : .85)*(1.-far1);
  rough=lerp(rough,.07,pane*.9);
  float lit=dice<Clock.w*(.25+.9*kind)*(1.-broken) ? 1. : 0.;
  shine=glass*(1.-k)*lit*float3(1.,.66,.32)*(.5+.9*fate.hash(one.x*7.7+one.y*3.3+mine.x*.8))*Harm.w;
  // Pieces of the wall have come off, more of them high up. Behind are dark rooms between the floors.
  float gap=0.;
  if(torn>0.) {
   float2 spot=wall+mine*3.7+17.*floor(side*2.+.5);
   gap=.62*fate.patch(spot*float2(.21,.33))+.27*fate.patch(spot*float2(.63,.9))+.11*fate.patch(spot*float2(2.3,2.9));
   gap=torn*smoothstep(-.02,.02,torn*(.34+.26*High.x/max(High.y,1.))-gap*.92+.06);
   float slab=saturate((in1.y-.43)/soft.y+.5)*(1.-far1)+.14*far1;
   c=lerp(c,lerp(float3(.028,.025,.022)*(.6+1.3*fate.hash(dice*3.1)),float3(.30,.28,.25),slab),gap);
   rough=lerp(rough,.95,gap); shine*=1.-gap;
  }
  // On fire: in some of the rooms, with soot on the wall above. The flames fill a window from below.
  if(Harm.y>0.) {
   float ablaze=1.-smoothstep(Harm.y-.04,Harm.y,fate.hash(mine.x*1.7+mine.y*6.1)+1e-3);
   if(ablaze>0.) {
    float2 near1=float2(.23,.41);
    float here=smoothstep(.50,.62,fate.patch((one+mine)*near1)), below=smoothstep(.50,.62,fate.patch((one+mine-float2(0.,1.))*near1));
    float flick=.7+.3*sin(Clock.x*(9.+5.*dice)+dice*40.)*sin(Clock.x*(5.3+3.*dice)+3.);
    float rise=.5+.5*in2.y, tongue=.5+.5*sin(in2.x*5.+dice*20.+2.*sin(Clock.x*(3.+2.*dice)+in2.x*3.))*sin(Clock.x*(7.+3.*dice)+in2.x*9.);
    float flame=lerp(smoothstep(0.,.45,(.55+.5*tongue)*(1.15-.35*abs(in2.x))-rise),.55,far1)*flick;
    float open=max(glass,.8*gap);
    shine=lerp(shine,open*(flame*lerp(float3(2.6,.62,.06),float3(4.2,1.9,.35),saturate(flame*1.3-rise*.6))+float3(.30,.07,.008)),ablaze*here*(1.-k));
    float up1=frac(wall.y)-.5, over=max(here*smoothstep(half1.y-.05,half1.y+.05,up1),below*smoothstep(half1.y,-.5,up1+.0)*.9);
    c*=1.-ablaze*(1.-k)*(.86*over*exp(-3.*max(in1.x-half1.x,0.))+.25+.4*here*glass);
   }
  }
 }
 else {
  // Tiles in rows down a slope, and gravel or felt on a flat roof, with what the weather has left on them.
  float2 mine=floor(64.*Luck+.5);
  float steep=length(side);
  if(steep>.12 && steep<.93) {
   float2 along=float2(-side.y,side.x)/steep;
   float2 tile=float2(dot(Off,along)/.26,(High.y-High.x)/steep/.36), wide=fwidth(tile)+1e-4;
   float near1=saturate(1.4-1.6*wide.y), near2=saturate(1.4-1.6*max(wide.x,wide.y)), row=floor(tile.y);
   c*=1.-near1*.34*(1.-smoothstep(.0,.30,frac(tile.y)));
   c*=1.+near2*(.30*fate.hash(floor(tile.x+.5*row)+row*57.+mine.x)-.15);
   c*=.74+.46*fate.patch(tile*float2(.09,.13)+mine)+.10*fate.patch(tile*float2(.5,.37)+mine);
   c=lerp(c,float3(.085,.095,.05),.5*smoothstep(.62,.9,fate.patch(tile*float2(.13,.17)+mine*3.))*step(.5,fate.hash(mine.y*7.1)));
   // Windows in some of the slopes.
   float2 cell1=float2(tile.x/13.,(High.y-High.x)/3.1), in3=abs(frac(cell1)-.5), soft3=fwidth(cell1)+.01;
   float light=step(fate.hash(dot(floor(cell1),float2(5.3,17.9))+mine.x+31.*floor(side.x*2.+.5)),.28)*step(.45,fate.hash(mine.x*1.9))*step(1.,High.y-High.x)*step(5.5,High.x);
   float pane3=light*saturate((float2(.115,.2)-in3).x/soft3.x+.5)*saturate((.2-in3.y)/soft3.y+.5)*(1.-k);
   c=lerp(c,float3(.05,.06,.075),pane3); rough=lerp(rough,.08,pane3);
  } else if(steep<=.12) {
   float2 g=At.xy/100.;
   c*=.55+.34*fate.patch(g*.21+mine)+.22*fate.patch(g*.9+mine)+.10*fate.hash(dot(floor(g*6.),float2(12.9,78.2)))*saturate(1.3-fwidth(g.x)*6.);
  } else c*=.8+.3*fate.patch(High.x*float2(.9,1.3)+mine); // the sides of what stands on a roof
 }
 float speck=fate.hash(floor(dot(At,float3(.021,.033,.027))));
 c=lerp(c,float3(.22,.18,.145)*(.55+.9*speck),.6*k);
} else if(Kind.x>3.5 && Kind.x<4.5) {
 float x=abs(Luck.x), wide=fwidth(Luck.x)+.01;
 // Motorways, main roads and streets have a line in the middle and a pavement, lanes and paths have neither, and railways have rails.
 float walk=Kind.y>.5 && Kind.y<2.5 ? smoothstep(.70,.70+wide,x) : 0.;
 float dash=(Kind.y<2.5 ? 1. : 0.)*(1.-smoothstep(.012,.012+wide,x))*step(.5,frac(Luck.y/9.))*saturate(.03/wide);
 c=Kind.y<3.5 ? float3(.085,.085,.09) : Kind.y<4.5 ? float3(.34,.30,.24) : float3(.17,.145,.125);
 c=lerp(lerp(c,float3(.27,.265,.255),walk),float3(.6,.6,.58),dash);
 if(Kind.y>4.5) c=lerp(c,float3(.30,.27,.25),(1.-smoothstep(.02,.02+wide,abs(x-.46)))*saturate(.05/wide));
 // A lamp every 35 metres, on one side and then on the other, 8 metres up. On a flat street its light falls off with the cube of the way.
 // Where they are too far off to be told apart, a third of that is left on average.
 if(Kind.y<3.5 && Harm.z>0.) {
  float turn=Luck.y/35., nth=floor(turn), along2=(turn-nth-.5)*35., off2=(Luck.x-(frac(nth*.5)>.25 ? .8 : -.8))*5.;
  float pool=pow(64./(64.+along2*along2+off2*off2),1.5);
  shine=float3(1.,.70,.38)*Harm.z*lerp(pool,.34,saturate(fwidth(Luck.y)/12.-.4));
 }
} else if(Kind.x>4.5 && Kind.x<5.5) {
 float2 g=At.xy/100.;
 c*=.86+.10*sin(g.x*.21+2.*sin(g.y*.13))+.08*fate.hash(dot(floor(g/1.7),float2(12.9,78.2)));
}
// What is left of the houses lies on the streets and the grass between them.
if(Kind.x>3.5 && Kind.x<5.5 && Fall.x>0. && Blow.z>0.) {
 float2 g=At.xy/100.;
 float lies=.55*fate.patch(g*.11)+.30*fate.patch(g*.43)+.15*fate.patch(g*1.7);
 c=lerp(c,float3(.21,.18,.15)*(.6+.8*fate.patch(g*2.3)),.85*smoothstep(.62-.45*Fall.x-.12*Fall.z,.72-.45*Fall.x-.12*Fall.z,lies)*saturate(Fall.x*1.5)*saturate(Blow.z/3.));
}
Rough=lerp(rough,.9,max(Load.x,Fire.z)*saturate(up*1.6+.1));
// Towards the edge of the town everything takes on the colour that its place has in the satellite pictures, or the town would end at a line.
if(leaves>0. && Sharp.r+Sharp.g>0.) {
 float3 d=normalize(world+float3(0.,0.,6371000.)), apart=float3(d.xy,d.z-1.)*6371000.-SharpAt;
 float2 at=float2(dot(apart,SharpEast),-dot(apart,SharpNorth))/24000.;
 float atMax=max(abs(at.x),abs(at.y));
#define FROMABOVE(T,Wide,Mip) Texture2DSampleLevel(T,View.SharedTrilinearClampedSampler,at/Wide+.5,Mip)
#define GROUND(C) ((C)/(1.+1.6*(C))) // as in M_Ground, and so is what follows
 float4 s1=FROMABOVE(Near1,4.,log2(pixel/47.)), s0=FROMABOVE(Near0,1.,log2(pixel/11.7));
 float seen1=s1.a*Sharp.g*(1.-smoothstep(.40,.49,atMax/4.)), seen0=s0.a*Sharp.r*(1.-smoothstep(.40,.49,atMax));
 float3 e=normalize(d.x*East-d.y*North+d.z*Up);
 float2 uv=float2(atan2(e.y,e.x)/6.2831853+.5,.5-asin(clamp(e.z,-1.,1.))/3.14159265);
 float match=clamp((dot(Texture2DSampleLevel(Earth,EarthSampler,uv,3.3).rgb,.333)+.01)/(dot(GROUND(FROMABOVE(Near3,64.,6.).rgb),.333)+.01),.75,1.3);
 float3 there=lerp(GROUND(s1.rgb),GROUND(s0.rgb),seen0)*lerp(1.,match,step(.5,Sharp.a));
 leaves*=max(seen1,seen0);
 c=lerp(c,there,(Kind.x>3.5 && Kind.x<5.5 || Kind.x>6.5 ? 1. : .6)*leaves);
 Rough=lerp(Rough,.9,leaves);
}
// Charred where it faced the fireball.
c*=1.-.8*Fall.w*saturate(.25+dot(side,Fire.xy)*1.5)*(Kind.x>6.5 ? 0. : 1.);
c=lerp(c,float3(.30,.285,.265),Load.x*saturate(up*1.6+.12));
c=lerp(c,float3(.78,.81,.86),Fire.z*saturate(up*1.6+.1)); // snow
Emissive=shine;
return c;
""",
    {
        **given,
        "Paint": (node(houses, "VertexColor"), ""),
        "N": (normal, ""),
        "Where": (node(houses, "WorldPosition", world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), ""),
        **{name: (vector(houses, name), "RGBA") for name in ("Sharp", "Edge")},
        **{name: (vector(houses, name), "RGB") for name in ("East", "North", "Up", "SharpAt", "SharpEast", "SharpNorth")},
        **{name: (node(houses, "TextureObjectParameter", parameter_name=name, texture=earth, sampler_type=KINDS[earth]), "") for name in ("Earth", "Near0", "Near1", "Near3")},
    },
    u.CustomMaterialOutputType.CMOT_FLOAT3,
    extra=(
        ("Emissive", u.CustomMaterialOutputType.CMOT_FLOAT3),
        ("Rough", u.CustomMaterialOutputType.CMOT_FLOAT1),
    ),
)
output(look, "", "BASE_COLOR")
output(look, "Emissive", "EMISSIVE_COLOR")
output(look, "Rough", "ROUGHNESS")
output(node(houses, "Constant", r=0.35), "", "SPECULAR")
finish(houses)

# The trees among them: Art/forest.py. They fall and burn as the houses do, and every tree is one instance.
#   Own    = where it stands in metres north and east, and how high the ground is there
#   Dice   = two numbers from 0 to 1 for each tree, and how tall it is
#   Twig   = how much of the sky a twig sees, and a number from 0 to 1 for each, with 2 more for wood
leaves_map, facing_map = (assets.load_asset(f"/Game/Trees/{name}") for name in ("T_Leaves", "T_Facing"))
trees = material("M_Tree", two_sided=True, tangent_space_normal=False, blend_mode=u.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.4, shading_model=u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
if not WANTED or "M_Tree" in WANTED:
    trees.set_editor_property("used_with_instanced_static_meshes", True, QUIET)


def each(first):
    # By way of the vertices, for on phones the pixels do not know which tree they belong to.
    carried = node(trees, "VertexInterpolator")
    assert lib.connect_material_expressions(node(trees, "PerInstanceCustomData3Vector", data_index=first), "", carried, "")
    return carried


stands = {name: node(trees, "PerInstanceCustomData3Vector", data_index=i) for name, i in (("Own", 0), ("Dice", 3))}
place = node(trees, "LocalPosition", local_origin=u.LocalPositionOrigin.PRIMITIVE)
given = {
    "At": (place, ""),
    **{name: (vector(trees, name), "RGBA") for name in ("Blow", "Fall", "Load", "Clock", "Harm", "Rings")},
    "Falls": (node(trees, "TextureObjectParameter", parameter_name="Falls", texture=borders, sampler_type=KINDS[borders]), ""),
    **{name: (vector(trees, name), "RGB") for name in ("AxisX", "AxisY", "AxisZ", "Fire")},
}
PLANT = """
float2 Off=At.xy/100.-Own.xy, High=float2(At.z/100.-Own.z,Dice.z), Luck=Dice.xy;
"""
moved = custom(
    trees,
    PLANT
    + FATE
    + """
if(gone) return -AxisZ*6000.;
float3 p=float3(Off,High.x);
float after=fate.when(base,Luck,Blow,Clock);
float2 to=Blow.xy, any=float2(cos(6.283*Luck.y),sin(6.283*Luck.y));
// It goes over with the wind and lies that way. One that stands bends while it blows.
float k=fate.tree(base,Luck,Blow,Fall,Clock);
if(dot(to,to)<.5) to=any;
float share=saturate(High.x/max(High.y,1.));
float tilt=1.46*k+(1.-k)*.45*saturate(4.*Fall.y+.1)*step(0.,after)*exp(-max(after,0.)/2.5)*share*dot(Blow.xy,Blow.xy);
float along=dot(p.xy,to);
float3 q=float3(p.xy-along*to+to*(along*cos(tilt)+p.z*sin(tilt)),max(p.z*cos(tilt)-along*sin(tilt)*(1.-.6*k),.15*k));
if(k<=0.) q.z=lerp(q.z,p.z,step(p.z,0.)); // the foot goes into the ground
q.xy+=to*k*Fall.z*30.*Luck.y;
q.xy+=any*clamp(sin(6.2832*(Load.w*Clock.x+Luck.y))*Load.z*(1.+.12*max(p.z,0.)),-3.,3.);
// A light wind, which every tree feels at another moment and its twigs more than its stem. That is drawn.
float twig=Twig.y<1.5 ? 1. : 0.;
q.xy+=(1.-k)*share*share*(.05*High.y*.12*sin(Clock.x*.9+6.283*Luck.x+.05*base.x)*any+twig*.03*float2(sin(Clock.x*2.3+40.*Twig.y),cos(Clock.x*1.9+53.*Twig.y)));
q-=p;
return (AxisX*q.x+AxisY*q.y+AxisZ*q.z)*100.;
""",
    {**given, **{name: (source, "") for name, source in stands.items()}, "Twig": (coordinates(trees, 1), "")},
    u.CustomMaterialOutputType.CMOT_FLOAT3,
)
output(moved, "", "WORLD_POSITION_OFFSET")
cut = {
    "Tex": (node(trees, "TextureSample", texture=leaves_map, sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR), "RGBA"),
    "Face": (node(trees, "TextureSample", texture=facing_map, sampler_type=u.MaterialSamplerType.SAMPLERTYPE_NORMAL), ""),
}
where = node(trees, "VertexInterpolator")
assert lib.connect_material_expressions(place, "", where, "")
known = {**given, "At": (where, ""), "Own": (each(0), ""), "Dice": (each(3), ""), "Twig": (coordinates(trees, 1), ""), "Bark": (coordinates(trees, 0), ""), **cut}
known["Round"] = (node(trees, "VertexNormalWS"), "")
look = custom(
    trees,
    PLANT
    + FATE
    + """
float wood=Twig.y>1.5 ? 1. : 0., own=frac(Twig.y);
float after=fate.when(base,Luck,Blow,Clock);
float3 c=Tex.rgb;
// Each tree has a green of its own, and it is darker where little light gets to.
c*=lerp(float3(.80,.92,.85),float3(1.34,1.0,.85),Luck.y)*(.88+.24*own);
float2 g=Bark.xy*float2(14.,2.6);
float3 bark=float3(.105,.082,.064)*(.45+.75*fate.patch(g+Luck*40.)+.35*fate.patch(g*float2(2.7,3.1)));
c=lerp(c,bark,wood);
c*=lerp(.42,1.,saturate(Twig.x));
// The blast tears off leaves, and heat burns them away. Which ones is drawn. Bare boughs are left.
float bare=saturate(1.25*Fall.w+.85*Fall.y*step(.01,Fall.y))*step(0.,after+3.*step(.01,Fall.w));
// Far away the holes between the leaves run into them, until a twig is evenly half transparent and nothing of it is left. So it is made denser.
float2 across=ddx(Bark.xy*2048.), down=ddy(Bark.xy*2048.);
float dense=1.+.125*log2(max(max(dot(across,across),dot(down,down)),1.));
Mask=wood>.5 ? 1. : saturate(Tex.a*dense)*step(bare,own+.02);
float3 n=normalize(Round);
n=normalize(n+(1.-wood)*.8*(AxisX*Face.x+AxisY*Face.y));
Facing=n;
c=lerp(c,float3(.05,.04,.032),Fall.w*(.75+.2*wood)); // charred
float up=dot(n,AxisZ);
c=lerp(c,float3(.30,.285,.265),Load.x*saturate(up*1.3+.25));
c=lerp(c,float3(.78,.81,.86),Fire.z*saturate(up*1.5+.05)); // snow
// Light comes through leaves yellower than it went in.
Through=(1.-wood)*(1.-saturate(Fall.w+Load.x+Fire.z))*c*float3(1.25,1.35,.55);
return c;
""",
    known,
    u.CustomMaterialOutputType.CMOT_FLOAT3,
    extra=(
        ("Mask", u.CustomMaterialOutputType.CMOT_FLOAT1),
        ("Facing", u.CustomMaterialOutputType.CMOT_FLOAT3),
        ("Through", u.CustomMaterialOutputType.CMOT_FLOAT3),
    ),
)
output(look, "", "BASE_COLOR")
output(look, "Mask", "OPACITY_MASK")
output(look, "Facing", "NORMAL")
output(look, "Through", "SUBSURFACE_COLOR")
output(node(trees, "Constant", r=0.75), "", "ROUGHNESS")
output(node(trees, "Constant", r=0.25), "", "SPECULAR")
finish(trees)

# Smoke and flames of the houses that burn around the observer. The way the smoke goes and how much light it stops come from the model
# (ImpactSmoke.cpp). Its billows and the flames are drawn.
#   Side   = -1 to 1 across the strip, and half its width in metres
#   Along  = metres from the fire, and the depth of the smoke through the middle. For flames 0 to 12 from their foot to their tip, and -1
#   Own    = a number from 0 to 1 for each fire, plus 100 times how long a metre of its smoke looks on average to the eye, against a metre
#            across it; and its rank: it burns while a larger share of the houses does
#   Tilt   = how steeply the strip goes up, in radians, and metres from the fire as they look to the eye, all of them divided by that
#            average. For the trail of an asteroid it is the way of the strip instead, with the wind and upwards
#   Wind   = where it blows to, and metres per second
#   Upward = away from the ground, and seconds
#   Sun    = towards it, and the share of the houses that burn
#   Reach  = how many metres the smoke has got since the first fires
smoke = material(
    "M_Smoke",
    blend_mode=u.BlendMode.BLEND_ALPHA_COMPOSITE,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
wisp = {
    **{name: (coordinates(smoke, i), "") for i, name in enumerate(("Side", "Along", "Own", "Tilt"))},
    "Wind": (vector(smoke, "Along"), "RGBA"),
    "Upward": (vector(smoke, "Up"), "RGBA"),
    "Sun": (vector(smoke, "SunDirection"), "RGBA"),
    "Eye": (node(smoke, "CameraPositionWS"), ""),
    # 1 for the trail that an asteroid leaves in the air. Then Own is its brightness against the brightest place and the second at which it
    # comes to be, Upward.w is the time, and Sun.w what is left of it to be seen.
    "Wake": (node(smoke, "ScalarParameter", parameter_name="Wake", default_value=0), ""),
    "Reach": (node(smoke, "ScalarParameter", parameter_name="Reach", default_value=1e6), ""),
}
turned = custom(
    smoke,
    """
// Each strip turns its flat side to the eye.
float2 tilt=Wake>.5 ? Tilt.xy : float2(cos(Tilt.x),sin(Tilt.x));
float3 way=normalize(Wind.xyz*tilt.x+Upward.xyz*tilt.y), seen=normalize(Where-Eye), out1=cross(way,seen);
out1/=max(length(out1),.15);
if(Wake>.5) {
 // It swells within seconds, then spreads slowly, and rises by about its own width.
 float age=max(Upward.w-Own.y,0.);
 float wide=(.3+.7*(1.-exp(-age/2.5)))*(1.+min(age,1200.)/260.);
 return (out1*Side.x*wide*1.25+Upward.xyz*1.3*(1.-exp(-age/110.)))*Side.y*100.*step(Own.y,Upward.w);
}
float grow=smoothstep(Own.y-.02,Own.y+.12,Sun.w);
return out1*Side.x*Side.y*100.*lerp(.35,1.,grow)*(grow>0. ? 1. : 0.);
""",
    {**wisp, "Where": (node(smoke, "WorldPosition", world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), "")},
    u.CustomMaterialOutputType.CMOT_FLOAT3,
)
output(turned, "", "WORLD_POSITION_OFFSET")
puff = custom(
    smoke,
    """
if(Wake>.5) {
 float age=Upward.w-Own.y;
 if(age<=0.) return 0.;
 float wide=(.3+.7*(1.-exp(-age/2.5)))*(1.+min(age,1200.)/260.), m=Side.y*wide*1.25, across=Side.x*1.25;
 float2 q=float2(across*wide*Side.y,Along.x);
 // In fixed sizes that take over from one another, as for the smoke below.
 float size=max(log2(max(Side.y,30.)/30.),0.), n=0., all=0., pixel=max(length(fwidth(q)),.01);
 for(int k=0;k<5;k++) {
  float d=frac(size)+k, j=floor(size)+1.-k, s=33.*exp2(j);
  float share=(d<1. ? d : pow(.62,d-1.))*saturate(5.-d)*smoothstep(1.,4.,s/pixel);
  n+=share*Dice.SampleLevel(DiceSampler,float3(q/s/8.+j*.31,age*.0006+j*.37),0).r; all+=share;
 }
 n=all>0. ? n/all : .5;
 // The hot air in it turns over and draws it apart into two.
 float two=smoothstep(8.,60.,age), x=abs(across)+.5*(n-.5);
 float round1=lerp(sqrt(saturate(1.-x*x)),sqrt(saturate(1.-pow((x-.52)/.46,2.))),two);
 // Air that is stirred mixes dust outwards, so that it thins out towards the edge in a bell shape and not all at once.
 float bell=pow(lerp(saturate(1.-x*x),saturate(1.-pow((x-.52)/.46,2.)),two),4.)*1.93; // as much dust as before
 float depth=Along.y*bell/wide*(.3+1.6*n)*smoothstep(.004,.05,Own.x)*exp(-age/1500.);
 float hides=1.-exp(-depth);
 float3 way=normalize(Wind.xyz*Tilt.x+Upward.xyz*Tilt.y), seen=normalize(Where-Eye), out1=normalize(cross(way,seen));
 float3 face=normalize(out1*sign(Side.x)*lerp(abs(across),(abs(across)-.52)/.46,two)-seen*max(round1,.2)+Upward.xyz*(n-.5)*1.5);
 float light=saturate(.35+.65*dot(face,normalize(Sun.xyz)))*(.5+n), day=smoothstep(-.06,.25,dot(normalize(Upward.xyz),normalize(Sun.xyz)))*length(Sun.xyz);
 float3 c=float3(.80,.77,.73)*(1.5*float3(.95,.88,.78)*day*light+float3(.17,.23,.33)*day+.004);
 // The air in it still glows for some seconds.
 float hot=Own.x*exp(-age/2.2);
 return float4(c*hides+float3(1.,.62,.28)*(14.*hot+2.*sqrt(Own.x)*exp(-age/7.))*round1*(.5+n),hides)*Sun.w;
}
float grow=smoothstep(Own.y-.02,Own.y+.12,Sun.w);
if(grow<=0.) return 0.;
float high=dot(normalize(Upward.xyz),normalize(Sun.xyz)), day=smoothstep(-.06,.25,high)*length(Sun.xyz);
float t=Upward.w, x=Side.x*Side.y;
if(Along.y<0.) {
 // Flames: tongues that rise and tear off.
 float h=Along.x/12.;
 float2 q=float2(x*.09,Along.x*.05-t*.55);
 float n=Dice.SampleLevel(DiceSampler,float3(q+frac(Own.x)*7.,t*.11),0).r*.6+Dice.SampleLevel(DiceSampler,float3(q*2.3+frac(Own.x)*3.,t*.23+.4),0).r*.4;
 float body=saturate((1.-abs(Side.x))*1.7)*saturate(1.25-h);
 float f=smoothstep(.62,1.,n+body*.75-.35*h)*grow;
 return float4(lerp(float3(5.,1.0,.08),float3(9.,4.6,1.1),smoothstep(.3,1.,f))*f,.25*f);
}
// Eddies carried along by the wind, larger ones further out. Those too small to be seen are left out.
// Their sizes are fixed steps that take over from one another, or those that grow on the way would be drawn out into fringes.
// Smoke that drifts away from the eye, or towards it, looks shorter than it is, but its billows are as round from there as from the side.
// So whatever is squeezed one way is made as narrow the other way.
float squeezed=max(floor(Own.x)*.01,.1), own1=frac(Own.x), size=max(log2(max(.75*Side.y/squeezed,7.)/7.),0.), n=0., all=0.;
float2 q=float2(x/squeezed,Tilt.y);
float pixel=max(length(fwidth(q)),.01);
q.y-=t*max(Wind.w,1.)*1.2;
for(int k=0;k<5;k++) {
 float d=frac(size)+k, j=floor(size)+1.-k, s=7.*exp2(j), c1=cos(1.8-1.1*j), s1=sin(1.8-1.1*j);
 float share=(d<1. ? d : pow(.6,d-1.))*saturate(5.-d)*smoothstep(1.,4.,s/pixel);
 // A random number every s metres, in directions of its own, and smooth between them.
 float3 p=float3(q.x*c1+q.y*s1,q.y*c1-q.x*s1,1.5*t)/s+64.*(own1*float3(3.1,3.1,9.)+j*float3(.37,.21,.41)), whole=floor(p);
 p-=whole; p=whole+p*p*(3.-2.*p)+.5;
 n+=share*Dice.SampleLevel(DiceSampler,p/64.,0).r; all+=share;
}
n=saturate(((all>0. ? n/all : .5)-.5)*2.6+.5);
// Clear air eats into it from the sides, further where there is little smoke.
float full=saturate(1.15*(1.-Side.x*Side.x)+1.2*(n-.57)), round1=sqrt(full);
float depth=Along.y*pow(full,1.3)*(.5+1.1*n)*smoothstep(1.,.8,abs(Side.x))*grow*2.2;
// Its front rolls on with the wind, and far off it becomes part of the haze over the town.
float ragged=Along.x+(n-.5)*(80.+.9*Side.y);
depth*=smoothstep(0.,6.,Along.x+3.)*(1.-smoothstep(.55,1.,ragged/Reach));
float hides=(1.-exp(-depth))*(1.-smoothstep(350.,880.,ragged));
// Brown and black at first, paler where it is thin. Lit from the Sun's side, and by the fire from below.
float3 own=lerp(float3(.055,.048,.043),float3(.17,.155,.14),exp(-.6*depth));
float3 way=normalize(Wind.xyz*cos(Tilt.x)+Upward.xyz*sin(Tilt.x)), seen=normalize(Where-Eye), out1=normalize(cross(way,seen));
float3 face=normalize(out1*Side.x+(-seen)*max(round1,.2)+Upward.xyz*(n-.45)*1.6);
float light=saturate(.35+.65*dot(face,normalize(Sun.xyz)));
float3 c=own*(3.0*float3(.95,.88,.78)*day*light+float3(.28,.34,.44)*day*(.6+.4*dot(face,normalize(Upward.xyz)))+.004);
c+=float3(1.6,.42,.05)*exp(-Along.x/9.)*(.6+.8*n);
return float4(c*hides,hides);
""",
    {**wisp, "Dice": volume(smoke, "Dice"), "Where": (node(smoke, "WorldPosition"), "")},
)
output(mask(smoke, puff, "rgb"), "", "EMISSIVE_COLOR")
output(mask(smoke, puff, "a"), "", "OPACITY")
finish(smoke)

# The mushroom cloud, or the cloud of a volcano, inside a box around it. Light is followed through it in steps, from the eye and at each step
# towards the sun. How much dust, water and brown gas there is, how hot it is and how it moves come from the simulation
# (CloudFilm in the physics core) by distance from the axis, height and time. The simulation is the same on every side
# and knows nothing smaller than its cells, so the billows are drawn: they push the simulated surface in and out, and
# are carried along by the simulated air.
#   Matter  = light stopped per kilometre by dust, drops and nitrogen dioxide (in blue light), and kelvin
#   Motion  = outwards and up in m/s, speed of the eddies, and how far outside the surface it is, in widths of the picture
#   Billows = lumps of two sizes in red and alpha, which repeat
#   Base    = foot of the axis in metres, and how much is left of what is in the cloud
#   Axis    = upwards, and seconds since the explosion
#   Size    = radius, bottom and top of the picture in metres, and where it is in the film
#   Grow    = how fast the radius grows as a share of itself, how fast bottom and top rise in m/s, and how far the cloud
#             has replaced the fireball (0 to 1)
#   Lean    = how far the wind has pushed it sideways for each metre up, and where a stem that hangs in the air ends, in metres
#   Smoke   = how far out and up the hot air reaches. Fog beyond it is calm and has no billows. Then the radius of the
#             hot air again, which sets how large they are: the picture can be four times as wide while there is fog
#   Skin    = temperature of the surface where it is hotter inside. Known for the fireball as a whole; that creases are
#             hotter than bulges, which have been outside for longer, is drawn
#   Edge    = over how many metres the simulation blurs the surface, two of its cells. The surface of the fireball is as
#             hot as the gas that far inside, or the blur would hide it behind a layer of cold dust
#   The rock that rises above the wide cloud of a volcano falls back and bobs, once in 2 pi / N, five minutes in the stratosphere. That
#   sends out rings of waves like a stone in a pond: satellites see them. How long and high they are is drawn.
#   Turn    = how often the billows have turned over, how many seconds they are carried along each time, the power of the
#             distance from the axis that goes evenly across the picture, and how much shorter steps are near the ground
#   Cut     = the cloud is cut open towards the viewer and coloured by one quantity: 0 = no, 1 = by one of Matter, 2 = by one of Motion; then
#             the value from which on the scale of Shades is logarithmic, one over the length of that scale, and how bright white has to be
#   Pick    = which of the four numbers that is, and what makes the usual unit of it
#   Shades  = the colours of that quantity from as far below zero as above, as light that ends up as the colours of the key on the screen, and
#             how much of it is seen in the air around the cloud
CLOUD = """
struct Mist {
 float power;
 float rim; // where the edge of a volcano's cloud reaches out, below 1, and where it lags behind, above 1
 float flat; // 1 for the wide cloud of a volcano, 0 for a mushroom cloud
 float wide; // 1 as well for the plume of an asteroid over the head of whoever stands under it
 float fine; // whether the small lumps are wide enough to be seen from here, 0 to 1
 float close; // and whether those on them are, on a graphics card that is fast enough for them
 float ring; // how wide the picture of the lumps is, as a share of the radius of the cloud
 float invR, invSpan;
 float radU(float r) { float x=r*rim*invR; return power==1. ? x : pow(x,power); }
 float4 atUV(Texture3D t,SamplerState s,float qx,float qy,float qw) {
  return t.SampleLevel(s,float3(qx,qy,qw),0)*float4((step(qx,1.)*step(abs(qy-.5),.5)).xxx,1.);
 }
 float4 at(Texture3D t,SamplerState s,float3 p,float4 size) {
  return atUV(t,s,radU(length(p.xy)),(p.z-size.y)*invSpan,size.w);
 }
 float3 stops(float4 m) { return m.rrr+m.ggg+m.b*float3(.030,.244,1.); } // per km, in red, green and blue
 float3 stopsAt(Texture3D t,SamplerState s,float3 p,float4 size) {
  float qy=(p.z-size.y)*invSpan;
  if(qy<0. || qy>1.) return 0.;
  float qx=radU(length(p.xy));
  if(qx>1.) return 0.;
  return stops(t.SampleLevel(s,float3(qx,qy,size.w),0));
 }
 // The Earth is round: the distance along the ground, and the height above it. The arc for the slope x is x-x^3/3+x^5/5.
 float3 level(float3 p) {
  float l2=dot(p.xy,p.xy), h=6371000.+p.z, invH=1./h, x2=l2*invH*invH;
  float arcS=(6371000.*invH)*(1.-x2*(1./3.-.2*x2));
  return float3(p.xy*arcS,(l2+p.z*(12742000.+p.z))/(sqrt(l2+h*h)+6371000.));
 }
 float3 push; // what the large lumps around here do to the small ones
 float big, calm;
 float wave; // of the rings
 void around(Texture3D t,SamplerState s,float3 q,float3 seed,float rim1) {
  push=0.; big=0.; calm=1.;
  if(flat>0.) {
   // The picture repeats, which shows across a cloud that is much wider than its lumps. So larger ones, turned, push these
   // about and lie under them. Further out the air has had more time to calm down.
   float3 far=float3(.8*q.x-.6*q.y,.6*q.x+.8*q.y,q.z);
   float4 w=t.SampleLevel(s,far*min(.171,1.5*ring)+seed.zxy,0), m=t.SampleLevel(s,far.yxz*.43+seed.yzx,0);
   calm=1.-.6*saturate(1.2*length(q.xy)*ring)*(1.-rim1); // but its edge is ragged
   push=.5*(w.gbr-.5);
   big=.55*calm*(m.r+.4*m.a-.63)+1.5*(.7*w.r+.3*w.a-.5);
  }
 }
 // Lumps in the air at q, which has been moving at v for some time. Two sets take turns, so that neither is ever
 // pulled far out of shape. turn.zw is pre-normalised before the loop.
 float lumps(Texture3D t,SamplerState s,float3 q,float3 v,float4 turn,float3 seed) {
  q+=push;
  float4 a=t.SampleLevel(s,q-v*turn.x+seed,0), b=t.SampleLevel(s,q-v*turn.y+seed.yzx+.37,0);
  return (a.r+.4*a.a-.63)*turn.z+(b.r+.4*b.a-.63)*turn.w;
 }
 float finishLumps(Texture3D t,SamplerState s,float3 q,float3 v,float4 turn,float3 seed,float bump,float cl) {
  // From close by one sees that they have smaller ones on them.
  if(cl>0.) {
   q+=push;
   float3 r=float3(.8*q.x-.6*q.z,q.y,.6*q.x+.8*q.z)*3.1, w=float3(.8*v.x-.6*v.z,v.y,.6*v.x+.8*v.z)*3.1;
   float4 c=t.SampleLevel(s,r-w*turn.x+seed.zxy,0), d=t.SampleLevel(s,r-w*turn.y+seed.xzy+.61,0);
   bump+=.34*cl*((c.r+.4*c.a-.63)*turn.z+(d.r+.4*d.a-.63)*turn.w);
  }
  if(flat>0.) bump=.75*calm*fine*bump+big+wave;
  return bump<0. ? .6*bump : bump; // or the creases would turn into holes
 }
};
// Lightning: a line that is bent again and again, each time in shorter pieces and less far.
struct Spark {
 float any(float x) { return frac(sin(x*12.9898)*43758.5453)-.5; }
 float2 bent(float x,float seed) {
  float2 sum=0.;
  float far=.17, many=3.;
  for(int k=0;k<5;k++) {
   float c=floor(x*many), f=x*many-c;
   sum+=far*lerp(float2(any(c+seed),any(c+seed+57.)),float2(any(c+seed+1.),any(c+seed+58.)),f);
   far*=.6; many*=2.; seed+=131.7;
  }
  return sum;
 }
};
Mist mist;
mist.power=Turn.z;
mist.rim=1.;
mist.flat=1.-step(.9,Turn.w);
mist.wide=max(mist.flat,Under);
float3 up=normalize(Axis.xyz);
float3 ex=normalize(cross(up,abs(up.z)<.9 ? float3(0,0,1) : float3(0,1,0))), ey=cross(up,ex);
float3x3 turned=float3x3(ex,ey,up);
float3 ray=normalize(Where-Eye);
float sunLen=length(Sun);
float3 sunN=Sun/max(sunLen,1e-12);
// Upright again: the wind has only slid the layers over each other.
float2 lean=mul(turned,Lean.xyz).xy;
float3 o=mul(turned,Eye/100.-Base.xyz), d=mul(turned,ray), sun=mul(turned,sunN);
float facing=dot(ray,sunN);
o.xy-=lean*o.z; d.xy-=lean*d.z; sun.xy-=lean*sun.z;
float R=Size.x, L=min(R,1.05*Smoke.z);
mist.invR=1./R;
mist.invSpan=1./(Size.z-Size.y);
// The cloud of a volcano goes on to spread when it has long stopped to get thicker. Its lumps stop growing then too.
float S=mist.flat>0. ? min(L,160000.) : min(L,max(60000.,.6*Size.z)); // and so do those of a plume that has fallen back and spreads out above the air
mist.ring=1.3*S*mist.invR;
float oLen=length(o), rayDx=length(ddx(ray));
mist.fine=saturate(1.5-3.*oLen*rayDx/(.325*S));
mist.close=(1.-mist.flat)*step(Strides,1.3)*saturate(1.5-9.*oLen*rayDx/(.105*S));
// Where the line of sight is inside the cylinder, and in front of whatever is behind.
float a=dot(d.xy,d.xy), b=dot(o.xy,d.xy), c=dot(o.xy,o.xy)-R*R, root=b*b-a*c;
if(root<=0. || a<1e-12) return 0.;
root=sqrt(root);
float2 slab=(Size.yz-float2(R*R/12742000.,0.)-o.z)/(abs(d.z)<1e-5 ? 1e-5 : d.z);
float from=max(max((-b-root)/a,min(slab.x,slab.y)),0.), to=min(min((-b+root)/a,max(slab.x,slab.y)),length(Where-Eye)/100.*SceneZ/max(PixelZ,1.));
if(to<=from) return 0.;
float fine=max(2.*L,Size.z-Size.y)/64.*Strides, coarse=max(2.*R,Size.z-Size.y)/(Smoke.x<1e8 ? 110. : 64.)*Strides; // shorter in fog, which has fine sheets
// Steps as long as that would jump over a cloud that is a hundred times as wide as it is thick.
if(mist.flat>0.) { fine=min(fine,max((to-from)/110.,500.)*Strides); coarse=min(coarse,2.*fine); }
float grain=frac(52.9829189*frac(dot(Parameters.SvPosition.xy,float2(.06711056,.00583715)))+.618034*View.StateFrameIndexMod8);
float2 phase=frac(float2(Turn.x,Turn.x+.5));
float4 turn=float4((phase-.5)*Turn.y,1.-abs(2.*phase-1.));
turn.zw*=rsqrt(max(dot(turn.zw,turn.zw),1e-12));
float3 seed=frac(floor(Turn.x+float3(0.,.5,0.))*float3(.7548777,.5698403,.3819660));
float scale=1.3*S, invScale=1./scale, invL=1./L, invSizeZ=1./Size.z;
float invSmokeX=1./Smoke.x, invSmokeY=1./Smoke.y;
float invLeanSpan=Lean.w>1. ? 1./(Size.z-Lean.w) : 0.;
float skipScale=.75/(1.+length(lean));
float logR=mist.flat>0. ? log(R) : 0.;
float baseStop=.001*Base.w, bareHot=Bare>0. ? 600.*saturate(sunLen) : 0.;
float oXY=length(o.xy), growStep=Grow.x*step(L,S);
float e=.05*S, gradScale=R/e, eSpan=e*mist.invSpan;
// Scattering by grains and drops much larger than the wavelength is mostly forwards. Light that has bounced about for
// long gets as deep as Bohren (1987) works out for clouds, and dust swallows a little of it at every bounce.
float phase1=.64/pow(max(1.+.36-1.2*facing,.01),1.5);
float3 light=0., through=1.;
// Lightning on the outside of the ash column: a jagged line downwards with two branches, and the glow that it leaves in the ash around it.
// Bolt = its direction from the axis, where it starts and how long it is as shares of the height, and how bright it is.
float boltAt=1e12, veiled=1.;
float3 bolt=0., heart=0.;
float spread=1e9; // of that glow, in square metres
if(Bolt.w>0.) {
 Spark spark;
 float pixel=rayDx, tall=Size.z*Bolt.z, most=0.;
 float wideX=0., wideY=0., wideZ=0.;
 for(int j=0;j<3;j++) {
  float at=.2*L;
  for(int k=0;k<4;k++) at=max(at-mist.at(Motion,MotionSampler,float3(at,0.,Size.z*(Bolt.y-.5*j*Bolt.z)),Size).w*R,300.);
  float wj=1.06*at+200.;
  if(j==0) wideX=wj; else if(j==1) wideY=wj; else wideZ=wj;
 }
 float2 away=float2(cos(Bolt.x),sin(Bolt.x)), aside=float2(-away.y,away.x);
 float3 last=0.;
 float dd=dot(d,d);
 for(int n=0;n<=80;n++) {
  int branch=n<=48 ? 0 : n<=64 ? 1 : 2;
  float x=branch==0 ? n/48. : branch==1 ? .25 : .54, y=branch==0 ? 0. : (n-(branch==1 ? 49 : 65))/15.;
  float2 off=spark.bent(x,Seed);
  float out1=x<.5 ? lerp(wideX,wideY,2.*x) : lerp(wideY,wideZ,2.*x-1.);
  float3 now=float3(away*(out1+.4*abs(off.y)*tall)+aside*off.x*tall,Size.z*Bolt.y-x*tall);
  if(branch>0) {
   float2 more=spark.bent(y,Seed+31.*branch)-spark.bent(0.,Seed+31.*branch);
   float turn1=branch==1 ? 1. : -1.;
   now+=.34*tall*(float3(aside*turn1*.62*y,-.75*y)+float3(aside*more.x+away*abs(more.y),.4*more.y));
  }
  if(n>0 && n!=49 && n!=65) {
   float3 u=now-last, w=last-o;
   float uu=dot(u,u), ud=dot(u,d), wd=dot(w,d), wu=dot(w,u);
   float along=saturate((ud*wd-wu*dd)/max(uu*dd-ud*ud,1e-3));
   float3 q=last+u*along;
   float s=max(dot(q-o,d)/dd,1.), angle=length(o+d*s-q)/s;
   float ap=angle/(3.*pixel);
   float shine=(branch>0 ? .4*(1.-.8*y) : 1.-.5*x)*(14.*smoothstep(1.5*pixel,.4*pixel,angle)+.30/(1.+ap*ap));
   if(shine>most) { most=shine; boltAt=s; }
  }
  last=now;
  if(n==16) heart=now;
 }
 float sp=.35*wideY+1500.;
 spread=sp*sp;
 bolt=float3(.80,.86,1.)*Bolt.w*most;
}
// The heat that a fireball still gives off is known, and with it how hot its surface is on average. But smoke has cooled on the outside
// while the air inside is white-hot, and shows where the lumps part. As the heat goes with the fourth power of the temperature, that many
// creases must be open: this share of the surface, and so all that the lumps leave below this height. What has just been laid open is at
// 1,750 K or so for the few seconds until it is covered again (cloudSkinTemperature). Half of the lumps are above .065, and those in front
// hide some of the creases behind them, for which there is .05 more.
float fresh=max(Skin,1750.), open=clamp(pow(saturate(Skin/1750.),4.),1e-4,.9999), odds=log(open/(1.-open));
float crease=.115+(odds<0. ? .05 : .075)*odds, inwards=mist.flat>0. || Bare>0. ? Edge : max(Edge,.16*S);
float3 low0=float3(0,0,Size.y);
bool cutOpen=Cut.x>.5;
if(cutOpen) {
 // Half of it is taken away, up to the plane through the axis that faces the viewer. The simulation is the same on every side, so this shows
 // all that it knows.
 float awayFrom=max(oXY,1e-3);
 float2 face=o.xy/awayFrom;
 float onward=-dot(d.xy,face), cutAt=onward>1e-9 ? awayFrom/onward : 1e30;
 if(cutAt>=to) return 0.;
 if(cutAt>=from) {
  float3 p=mist.level(o+d*cutAt);
  float r=length(p.xy), u0=mist.radU(r), rise=(p.z-Size.y)*mist.invSpan;
  if(u0<1. && rise>0. && rise<1. && p.z>-.02*Size.z) {
   float4 m0=mist.atUV(Motion,MotionSampler,u0,rise,Size.w);
   float sr=max(r*invSmokeX,p.z*invSmokeY);
   float swell=.40*min(S,(.12+.34*(1.-mist.flat)*smoothstep(.62,.95,p.z*invSizeZ))*S+1.4*r)*(1.-.9*smoothstep(1.,1.3,sr));
   float2 side=p.xy/max(r,1.);
   float2 n=(float2(Motion.SampleLevel(MotionSampler,float3(mist.radU(r+e),rise,Size.w),0).w,Motion.SampleLevel(MotionSampler,float3(u0,rise+eSpan,Size.w),0).w)-m0.w)*gradScale;
   n/=max(length(n),1.);
   float3 out3=float3(side*n.x,n.y)*swell, pQ=(p-low0)*invScale;
   float3 v=float3(side*(m0.x-r*growStep),m0.y-lerp(Grow.y,Grow.z,rise))*invScale;
   mist.wave=0.;
   mist.around(Billows,BillowsSampler,pQ,seed,abs(n.x));
   float bump=mist.finishLumps(Billows,BillowsSampler,pQ,v,turn,seed,mist.lumps(Billows,BillowsSampler,pQ,v,turn,seed),mist.close);
   float3 q=p-out3*bump;
   float4 moves=mist.at(Motion,MotionSampler,q,Size), has=Cut.x>1.5 ? moves : mist.at(Matter,MatterSampler,q,Size);
   float value=dot(has,Pick)-(Cut.x>1.5 ? 0. : 273.15*Pick.a), far=value/Cut.y;
   float4 shade=Shades.SampleLevel(ShadesSampler,float2(.5+sign(far)*log(abs(far)+sqrt(far*far+1.))*Cut.z,.5),0);
   // Which way the air goes: noise smeared out along its path, and carried along by it.
   float2 across=float2(-face.y,face.x), at2=float2(dot(p.xy,across),p.z), flow=float2(moves.x*sign(at2.x),moves.y);
   float speed=length(flow), smear=.11*L, grains=1./(.55*L), lines=0.;
   flow/=max(speed,1e-3);
   for(int k=0;k<8;k++) {
    float2 q2=at2+flow*smear*((k+.5)/8.-.5);
    float3 one=float3((q2-flow*speed*turn.x)*grains,.13)+seed, two=float3((q2-flow*speed*turn.y)*grains,.13)+seed.yzx+.37;
    lines+=(Billows.SampleLevel(BillowsSampler,one,0).a-.5)*turn.z+(Billows.SampleLevel(BillowsSampler,two,0).a-.5)*turn.w;
   }
   float streak=1.+clamp(lines*.28,-.3,.3)*smoothstep(.5,8.,speed);
   // Its edge, as sharp as the screen can show it, with a pale line along it.
   float pixelM=max(cutAt*rayDx,1e-3), edgeM=m0.w*R-bump*swell, within=saturate(.5-edgeM/pixelM), rimline=1.-smoothstep(.8,1.8,abs(edgeM)/pixelM);
   float cover=max(within,shade.a*(1.-smoothstep(.8,1.,u0))*(1.-smoothstep(.85,1.,rise)));
   light=lerp(shade.rgb*streak,.75,.55*rimline)*Cut.w*max(cover,.55*rimline);
   through=1.-max(cover,.55*rimline);
   if(through.g<.015) return float4(light,1.)*Grow.w;
  }
 }
 from=max(from,cutAt);
}
// Every pixel starts somewhere else within the first step, or the steps would show as slices.
float3 p0=mist.level(o+d*from);
float t=from+(max(length(p0.xy)*invSmokeX,p0.z*invSmokeY)<1.35 ? fine : coarse)*grain;
int maxSteps=int((Smoke.x<1e8 ? 200. : 140.)/Strides);
float3 low=low0;
bool hasFar=false;
float3 cachedFar=0., cachedOver=0.;
for(int i=0;i<maxSteps && t<to;i++) {
 if(t<boltAt) veiled=through.g;
 float3 p=mist.level(o+d*t);
 // Real ones are never as straight as one that is worked out for all sides at once. How this one bends on its way up is drawn.
 if(mist.flat<=0. && !cutOpen) {
  float pzL=p.z*invL;
  p.xy+=.05*L*smoothstep(0.,.3*Size.z,p.z)*(sin(float2(1.9,1.6)*pzL+float2(1.,4.))+.5*sin(float2(4.3,3.7)*pzL+float2(2.7,.6)));
 }
 float r=length(p.xy);
 // Its front runs ahead in some places and lags behind in others. How far, 4% or so, is drawn, as is where.
 if(mist.flat>0. && !cutOpen) {
  if(r>.2*L) {
   float3 q=float3(p.xy/r,0.);
   float2 far=Billows.SampleLevel(BillowsSampler,.56*q+float3(0.,0.,.8*logR),0).ra, near=Billows.SampleLevel(BillowsSampler,1.9*q+float3(.3,.7,1.1*logR),0).ra;
   mist.rim=1.-smoothstep(.2,.8,r*invL)*(.15*(far.x+.4*far.y-.63)+.07*(near.x+.4*near.y-.63));
  } else mist.rim=1.;
 }
 float u0=mist.radU(r), rise=(p.z-Size.y)*mist.invSpan;
 float4 m0=mist.atUV(Motion,MotionSampler,u0,rise,Size.w);
 float sr=max(r*invSmokeX,p.z*invSmokeY);
 float stride=(sr<1.35 ? fine : coarse)*lerp(Turn.w,1.,saturate(3.*rise))
  *lerp(2.,1.,through.g); // what is behind half the cloud need not be as sharp
 // Where the stem of a cloud that hangs in the air ends, damp air turns to fog all at one height. That it frays there is drawn.
 // Around the axis the lumps are small, or they would be wider than the stem. Not so at the top, which would be as flat as a lid.
 // Fog that the shock leaves is calm. The dust that the wind behind it tears off the ground is not, and boils as it rolls outwards.
 float rolls=1.-smoothstep(.10,.28,p.z/max(.5*r,1./invSmokeX));
 float swell=.40*min(S,(.12+.34*(1.-mist.flat)*smoothstep(.62,.95,p.z*invSizeZ)+(Lean.w>1. ? .3*smoothstep(.25,.03,(p.z-Lean.w)*invLeanSpan) : 0.))*S+1.4*r)*(1.-lerp(.9,.45,rolls)*smoothstep(1.,1.3,sr));
 float gap=m0.w*R-.42*swell;
 // In whole strides, or all pixels would end up at the same distances from it and show as contour lines.
 if(gap>stride) { t+=stride*max(1.,floor(gap*skipScale/stride)); continue; }
 float2 side=p.xy/max(r,1.);
 // Outwards, and shorter in a crease between two bulges, where it turns around.
 float u1=mist.radU(r>=1. ? r+e : r*(r+e));
 float2 n=(float2(Motion.SampleLevel(MotionSampler,float3(u1,rise,Size.w),0).w,Motion.SampleLevel(MotionSampler,float3(u0,rise+eSpan,Size.w),0).w)-m0.w)*gradScale;
 n/=max(length(n),1.);
 float3 out3=float3(side*n.x,n.y)*swell;
 float3 v=float3(side*(m0.x-r*growStep),m0.y-lerp(Grow.y,Grow.z,rise))*invScale;
 mist.wave=mist.flat*950.*sqrt(26000./(26000.+r))*smoothstep(4000.,16000.,r)*n.y*sin(6.2832*(r/13000.-Axis.w/314.))/max(swell,1.);
 float3 pQ=(p-low)*invScale;
 mist.around(Billows,BillowsSampler,pQ,seed,abs(n.x));
 float thrMax=max(through.r,through.g);
 float primCl=thrMax>.15 ? mist.close : 0.;
 float bump0=mist.lumps(Billows,BillowsSampler,pQ,v,turn,seed);
 if(primCl>0. && m0.w*R>(bump0+.42*primCl)*swell+.04*R) primCl=0.;
 float bump=mist.finishLumps(Billows,BillowsSampler,pQ,v,turn,seed,bump0,primCl);
 // What is left outside of the surface thins out over the lumps, or a cloud that one can nearly see through would end like a pane of glass.
 float edge=mist.flat>0. ? 1. : 1.-smoothstep(-.05,.25,m0.w*R/max(swell,1.)-bump);
 if(edge<=0. && Bare<=0.) { t+=stride; continue; }
 float4 m=mist.at(Matter,MatterSampler,p-out3*bump,Size);
 m.rgb*=edge;
 // Fog beyond the hot air lies in thin sheets, for only damp layers turn white and dry ones between them stay clear. The model has one
 // dampness for all of them. Where they are is drawn, and that one can see through them.
 float calm=(1.-mist.flat)*smoothstep(1.,1.3,sr);
 if(calm>0. && m.g*baseStop*L>.005) {
  // Three looks in each step, or thin ones would be hit by one pixel and missed by the next.
  float white=0.;
  for(int k=0;k<3;k++) {
   float3 q=(float3(p.xy*.30,p.z*1.7)+float3(d.xy*.30,d.z*1.7)*stride*(k-1.)/3.)*invL;
   float sheet=.62*Billows.SampleLevel(BillowsSampler,q+.21,0).r+.38*Billows.SampleLevel(BillowsSampler,q.yxz*2.7+.43,0).r;
   white+=smoothstep(.43,.64,sheet)/3.;
  }
  m.g*=lerp(1.,.30*white,calm);
 }
 // The foot of a stem that hangs in the air frays into wisps. That is drawn, too.
 float up1=(p.z-Lean.w)*invLeanSpan/.17;
 if(Lean.w>1. && up1<1.) {
  if(up1<=-.12) m.rg=0.;
  else if(m.r+m.g>0.) {
   float3 q=float3(p.xy,.6*p.z)/(1.6*S);
   float wisp=.62*Billows.SampleLevel(BillowsSampler,q+.37,0).r+.38*Billows.SampleLevel(BillowsSampler,q.yzx*2.9+.11,0).r;
   float wf=smoothstep(0.,.6,1.25*up1-1.1*wisp+.15);
   m.rg*=wf*wf;
  }
 }
 if(Skin>500.) m.a=max(m.a,mist.at(Matter,MatterSampler,p-out3*bump-float3(side*n.x,n.y)*inwards,Size).a);
 // Hot air without any smoke in it is clear. In thin air it is once its glow is weaker than daylight on the ground, 10,000 candelas for each
 // square metre: a black body of 1,500 K.
 float hot=smoothstep(900.,1500.,m.a-bareHot)*(Bare>0. ? 1. : edge);
 float3 sm=mist.stops(m);
 float3 stop=sm*baseStop+(Bare>0. ? hot*hot : hot)*20.*invL;
 if(stop.g*L>.02) {
  float3 deep=0.;
  // All the way up through the cloud where that is wide, for hardly any light comes in from the side.
  float reach=0., part=.025*max(S,mist.wide*(Size.z-p.z)/max(sun.z,.2));
  bool doFar=!hasFar || thrMax>=.15;
  int kLim=doFar ? 5 : 2;
  for(int k=0;k<kLim;k++) {
   float3 q=p+sun*(reach+.5*part);
   if((sun.z>0. && q.z>Size.z+swell) || (sun.z<0. && q.z<Size.y-swell)) {
    if(k<=2 && doFar) cachedFar=0.;
    break;
   }
   // The lumps close by throw the shadows that are seen, the smallest ones too. Further on the ones of this place stand for all.
   float there=k<2 ? mist.finishLumps(Billows,BillowsSampler,(q-low)*invScale,v,turn,seed,mist.lumps(Billows,BillowsSampler,(q-low)*invScale,v,turn,seed),primCl) : bump;
   float3 dp=mist.stopsAt(Matter,MatterSampler,q-out3*there,Size)*(baseStop*part);
   if(k<2) deep+=dp;
   else { if(k==2) cachedFar=0.; cachedFar+=dp; }
   reach+=part;
   part*=2.1;
  }
  deep+=cachedFar;
  if(doFar) { cachedOver=mist.stopsAt(Matter,MatterSampler,p+float3(0,0,.1*S)-out3*bump,Size)*(baseStop*.2*S); hasFar=true; }
  float3 over=cachedOver;
  float3 white=min((m.g+m.r*float3(.97,.94,.88))/max(sm,1e-9),1.); // share of light that is scattered, not swallowed. Never more, or roots of it fail
  float3 dim=sqrt((1.-white)/(1.-.8*white)), sheen=(1.-dim)/(1.+dim), fades=sqrt(3.*(1.-white)*(1.-.8*white));
  float3 lit=5.*float3(.95,.88,.78)/12.566*(.5*white*phase1*exp(-deep)+sheen*(3.5*exp(-.5*deep)+2./(2.+.2*deep)*exp(-fades*deep)));
  // Deep under a cloud as wide as that of a volcano, or the plume of an asteroid, hardly anything is left of the light from the sky.
  float3 dark=lerp(1.,exp(-.06*deep),mist.wide);
  lit+=sheen*(float3(.16,.22,.32)*(2./(2.+.2*over))+.05)*dark;
  lit*=sunLen;
  // What there is comes from the side, from the pale sky beyond its edge: more on what faces outwards and on what is closer to that. How much
  // there is where one stands is worked out. How it is spread is drawn.
  if(mist.wide>0. && Aside>0.) {
   float inside=oXY<.95*R ? clamp((R-oXY)/max(R-r,.05*R),.4,3.) : 1.;
   lit+=Aside*(1.-dark)*sheen*float3(.27,.255,.225)*inside*(.45+.9*saturate(n.x))*(1.+clamp(bump,-.5,.5));
  }
  // The fireball shines on the fog around it like a lamp, less by its share of what one sees from there.
  if(calm>0. && Skin>800.) {
   float3 away=p-float3(0.,0.,max(Smoke.y-Smoke.x,0.));
   lit+=calm*h.glow(Skin)*Glare*.25*white*Smoke.x*Smoke.x/max(dot(away,away),Smoke.x*Smoke.x);
  }
  if(Bolt.w>0.) { float db=1.+dot(p-heart,p-heart)/spread; lit+=Bolt.w*float3(.50,.60,1.)*1.6/(db*db); }
  // Thin air that glows has nothing in it for the Sun to shine on but what dust and drops there are.
  if(Bare>0.) lit*=sm*baseStop/max(stop,1e-9);
  float3 part3=1.-exp(-stop*stride);
  float3 emit=0.;
  if(hot>0.) {
   if(mist.flat>0. || Bare>0.) {
    float skin=min(m.a,Skin*(1.-.3*clamp(bump,-.6,.8)));
    // The screen cannot show the glow as that much brighter than a white cloud, so the sunlight gets weaker instead.
    lit*=1.-hot*smoothstep(1350.,1900.,skin);
    emit=h.glow(skin)*hot*Glare;
   } else {
    float seen=smoothstep(crease+.05,crease-.05,bump);
    emit=h.fire(min(m.a,lerp(min(.75*Skin,1150.),fresh*(1.-.2*clamp(bump,-.6,.8)),seen)))*hot*Glare;
   }
  }
  light+=through*part3*(lit+emit);
  through*=1.-part3;
  if(max(through.r,through.g)<.015) break;
 }
 t+=stride;
}
light+=bolt*veiled;
through=saturate((through-.015)/.985); // where it stopped above, or the Sun would shine through what little is left
return float4(light,1.-dot(through,float3(.3,.59,.11)))*Grow.w;
"""
cloud = material(
    "M_Cloud",
    blend_mode=u.BlendMode.BLEND_ALPHA_COMPOSITE,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    disable_depth_test=True,  # it ends where something is in front, but starts where the box does
)
seen = custom(
    cloud,
    HEAT + CLOUD,
    {
        **{name: volume(cloud, name) for name in ("Matter", "Motion", "Billows")},
        **{name: (vector(cloud, name), "RGBA") for name in ("Base", "Axis", "Size", "Grow", "Lean", "Smoke", "Turn", "Bolt", "Cut", "Pick")},
        "Shades": (node(cloud, "TextureObjectParameter", parameter_name="Shades", texture=borders, sampler_type=KINDS[borders]), ""),
        "Seed": (node(cloud, "ScalarParameter", parameter_name="Seed", default_value=0), ""),
        "Sun": (vector(cloud, "SunDirection"), "RGB"),
        "Skin": (node(cloud, "ScalarParameter", parameter_name="Skin", default_value=0), ""),
        "Edge": (node(cloud, "ScalarParameter", parameter_name="Edge", default_value=0), ""),
        "Aside": (node(cloud, "ScalarParameter", parameter_name="Aside", default_value=0.12), ""),
        "Under": (node(cloud, "ScalarParameter", parameter_name="Under", default_value=0), ""),
        "Glare": (node(cloud, "ScalarParameter", parameter_name="Glare", default_value=1), ""),
        "Bare": (node(cloud, "ScalarParameter", parameter_name="Bare", default_value=0), ""),
        "Strides": (node(cloud, "ScalarParameter", parameter_name="Strides", default_value=1), ""),  # shorter ones on a fast graphics card
        "Where": (node(cloud, "WorldPosition"), ""),
        "Eye": (node(cloud, "CameraPositionWS"), ""),
        "SceneZ": (node(cloud, "SceneDepth"), ""),
        "PixelZ": (node(cloud, "PixelDepth"), ""),
    },
)
output(mask(cloud, seen, "rgb"), "", "EMISSIVE_COLOR")
output(mask(cloud, seen, "a"), "", "OPACITY")
finish(cloud)
