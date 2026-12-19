// Linear, material-aware weathering. World coordinates in metres. The
// derivatives are taken before any material-dependent texture lookups.
uniform sampler2DArray uSurveyColor;   // sRGB albedo (decoded by GL) + roughness
uniform sampler2DArray uSurveyRelief;  // normal.xy, AO, metal
uniform int uSurveyReady;
uniform sampler2D uBedPrint; // steel contacts / dispersed oxides
uniform vec4 uBedRect;

struct SamplePBR {
    vec3 base;
    vec3 slope;
    float rough;
    float cavity;
    float metal;
};

// Convert each projected normal map into a surface gradient. Projecting the
// blended gradient onto the actual tangent plane avoids mirrored seams.
SamplePBR readSurvey(vec3 p, vec3 n, float layer, float frequency, vec3 dx, vec3 dy) {
    vec3 w = n*n;
    w *= w;
    w *= w;
    w /= max(1e-6, w.x+w.y+w.z);
    vec3 uv = p * frequency;
    dx *= frequency;
    dy *= frequency;
    vec4 a = vec4(0.0);
    vec4 b = vec4(0.0);
    vec3 slope = vec3(0);
    for (int axis=0;axis<3;axis++) {
        float wt = w[axis];
        if(wt < 0.002) continue;
        vec2 q = axis==0 ? uv.zy : (axis==1 ? uv.xz : uv.xy);
        vec2 gx = axis==0 ? dx.zy : (axis==1 ? dx.xz : dx.xy);
        vec2 gy = axis==0 ? dy.zy : (axis==1 ? dy.xz : dy.xy);
        vec4 alb = textureGrad(uSurveyColor, vec3(q,layer),gx,gy);
        vec4 nor = textureGrad(uSurveyRelief,vec3(q,layer),gx,gy);
        a += wt*alb;
        b += wt*nor;
        vec2 xy = 2.0*nor.xy-1.0;
        xy /= sqrt(max(0.32,1.0-dot(xy,xy)));
        slope += wt*(axis==0 ? vec3(0,xy.y,xy.x) : (axis==1 ? vec3(xy.x,0,xy.y) : vec3(xy,0)));
    }
    return SamplePBR(a.rgb,slope-n*dot(slope,n),a.a,b.b,b.a);
}

// On a long flat flank the photographic maps tile every few metres.
// Blend three translated copies on a triangular lattice, carrying the
// exact same offsets through colour, roughness, relief and occlusion.
// Offsets are constant per cell vertex. The original derivatives keep
// mip selection stable at cell boundaries and in grazing views.
vec3 surveyOffset(vec2 v) {
    return 8.7*vec3(hash12(v+vec2(3.47,9.28)),hash12(v+vec2(9.35,4.52)),
                    hash12(v+vec2(.25,7.36)));
}
SamplePBR patchSurvey(vec3 p, vec3 n, float layer, float frequency,
                      vec3 dx, vec3 dy, vec2 uv) {
    vec2 st=vec2(uv.x-.57735*uv.y,uv.y*1.1547);
    vec2 cell=floor(st), f=fract(st);
    float flip=step(1.,f.x+f.y);
    vec3 w=vec3(abs(1.-f.x-f.y),mix(f,1.-f.yx,flip));
    w=w*w*(3.-2.*w);
    w/=dot(w,vec3(1.));
    SamplePBR a=readSurvey(p+surveyOffset(cell+flip),n,layer,frequency,dx,dy);
    SamplePBR b=readSurvey(p+surveyOffset(cell+vec2(1,0)),n,layer,frequency,dx,dy);
    SamplePBR c=readSurvey(p+surveyOffset(cell+vec2(0,1)),n,layer,frequency,dx,dy);
    float gain=inversesqrt(dot(w,w));
    return SamplePBR(a.base*w.x+b.base*w.y+c.base*w.z,
                     gain*(a.slope*w.x+b.slope*w.y+c.slope*w.z),
                     dot(w,vec3(a.rough,b.rough,c.rough)),
                     dot(w,vec3(a.cavity,b.cavity,c.cavity)),
                     dot(w,vec3(a.metal,b.metal,c.metal)));
}

void surveyWeather(vec3 P, vec3 n, int kind, float distanceToEye, float wear, float aperture,
                   inout vec3 base, inout vec3 N, inout float rough, inout float f0, inout float bump) {
    vec3 dx = dFdx(P), dy = dFdy(P);
    if(uSurveyReady==0) return;
    bool drift=kind==KIND_DRIFT;
    bool timber=kind==KIND_TIMBER;
    bool bed = kind==KIND_SEABED || kind==KIND_SEDIMENT || drift;
    bool deck = kind==KIND_DECK || timber;
    bool fringe = kind==KIND_RUSTICLE;
    bool shell = kind==KIND_HULL;
    bool castIron=kind==KIND_ANCHOR || kind==KIND_FURNACE;
    bool tube=kind==KIND_RAIL;
    bool promenade=kind==KIND_PROMENADE;
    bool iron = promenade || kind==KIND_STEEL || kind==KIND_SHACKLE || castIron || tube;
    bool rock = kind==KIND_ROCK;
    if(!(bed || deck || shell || fringe || iron || rock)) return;
    float s = P.z + 6.0;
    float close = 1.0-smoothstep(6.0,27.0,distanceToEye);
    float zone = smoothstep(-9.0,0.0,s)*(1.0-smoothstep(35.0,60.0,s));
    // Patches of different ages, with smaller pitting on top. Scale breaks
    // up the repeated 2 m texture at grazing angles on the long outer shell.
    float coarse = fbm3(P*vec3(0.52,0.31,0.43)+13.2,3);
    float chip = vnoise3(P*4.3+9.1);
    float runoff = vnoise2(vec2(s*5.87+P.x*2.53+1.07*coarse+.4*chip,P.y*.94));
    // The well has a different exposure history from the open forecastle.
    // Keep the mask in ship metres, including on curled plates and drifts.
    float well = uRoomId==0 ? smoothstep(34.1,38.3,s)*(1.-smoothstep(62.5,66.,s))*
        smoothstep(8.3,8.97,P.y)*(1.-smoothstep(21.,22.,P.y))*
        (1.-smoothstep(10.9,12.3,abs(P.x))) : 0.;
    float bedY=8.854+.0025*(s-34.)+.18*(1.-P.x*P.x*.0073);
    float contact=0.;
    float dustEdge=0.;
    if(well>0. && P.y<10.01 && (deck || iron)) {
        vec2 u=vec2(abs(P.x),s);
        // Wet iron collects along the L-section return, around the post
        // footings, the winch skids and the hole left by the mast step.
        vec2 h2=abs(vec2(P.x,s-48.9))-vec2(2.75,2.15);
        vec2 h3=abs(vec2(P.x,s-55.2))-vec2(2.65,1.95);
        float coaming=min(abs(length(max(h2,0.))+min(0.,max(h2.x,h2.y))),
                          abs(length(max(h3,0.))+min(0.,max(h3.x,h3.y))));
        float foot=min(length(u-vec2(4.8,43.6)),length(u-vec2(4.8,52.6)))-.42;
        float pad=min(length(max(abs(vec2(P.x+3.26,s-42.31))-vec2(.92,.84),0.)),
                      length(max(abs(vec2(P.x-3.91,s-54.55))-vec2(1.02,.90),0.)));
        foot=min(foot,length(vec2(P.x,s-39.55))-.76);
        float margin=min(min(coaming,max(0.,foot)),min(pad,abs(s-61.)));
        float ground=1.-smoothstep(.055,.65,P.y-bedY);
        contact=well*ground*exp(-margin*5.31);
        dustEdge=well*ground*exp(-margin*1.14);
    }
    vec3 slope = vec3(0);
    float ao = 1.0;
    if (bed || rock) {
        SamplePBR grain = readSurvey(P,n,2.0,bed?0.34:0.73,dx,dy);
        float l = dot(grain.base,vec3(.28,.57,.15));
        vec3 mud = mix(vec3(.086,.074,.06),vec3(.23,.204,.16),smoothstep(.32,.74,coarse));
        mud *= mix(.45,1.50,smoothstep(.055,.39,l));
        float foot = exp(-hullFootprintDistance(P)/2.6);
        mud = mix(mud,vec3(.074,.039,.023)*(.25+1.3*l),foot*(.38+.56*chip));
        base = bed ? mix(base*.56,mud,.59) : base*(.22+2.4*l);
        if (drift) {
            mud=mix(vec3(.039,.022,.015),vec3(.145,.112,.067),smoothstep(.29,.70,.52*coarse+.48*wear));
            base=mud*(.12+2.88*l)*(.63+.51*chip);
            if (uRoomId<=0 && P.z>55. && P.y>16.) base*=vec3(.64,.55,.42);
            f0=.007;
        } else base *= mix(.78,1.14,chip);
        if (bed && !drift && s<39.) {
            // A freshly slumped face is darker than the overlying ooze.
            // The ochre below the lip collects along downhill gullies.
            float edge = 1.-smoothstep(19.,39.,s);
            float stain = max(foot,1.-smoothstep(.20,.98,n.y));
            float gravel = smoothstep(.35,.68,.31*chip+.31*vnoise3(P*2.36+vec3(.53,1.,14.))+.22*coarse+.40*l);
            float unravel = .24+.76*smoothstep(.34,.76,.37*chip+.63*coarse);
            base=mix(base,vec3(.085,.046,.021)*(.37+2.4*l),stain*edge*unravel);
            base*=1.-edge*(.09+.32*gravel+.21*stain);
            float ripple=fbm2(P.xz*vec2(2.1,1.42)+chip*.29,2);
            base*=mix(1.,.71+.64*ripple,edge);
            bump+=.008*edge*(gravel-.5);
        }
        if(bed && !drift && uRoomId<=0 && P.z>51. && P.z<154. && abs(P.x)<41.) {
            // Smears follow the same downslope direction as the two falls.
            float along=P.z-.40*(abs(P.x)-13.);
            float flow=fbm2(vec2(abs(P.x)*.42,along*1.86)+.46*chip,3);
            float fall=min(abs(along-(P.x>0.?128.:93.5)),abs(along-(P.x>0.?76.5:133.))*1.26);
            float fan=(1.-smoothstep(4.,16.,fall))*(1.-smoothstep(17.,36.,abs(P.x)));
            float ochre=fan*smoothstep(.29,.74,.53*flow+.31*chip+.37*(1.-n.y)+.22*coarse);
            base=mix(base,vec3(.097,.051,.024)*(.22+2.16*l),ochre);
            base*=1.-.29*fan-.26*ochre;
            bump+=.014*fan*(flow-.5);

            // A contact print is rasterised once at build time. The coarser
            // plume breaks up in grain-scale channels instead of round stamps.
            vec2 uv=(P.xz-uBedRect.xy)/uBedRect.zw;
            vec2 contact=textureGrad(uBedPrint,uv,dx.xz/uBedRect.zw,dy.xz/uBedRect.zw).rg;
            float tooth = mix(.5,vnoise2(P.xz*21.3+chip),close);
            float iron=contact.g*smoothstep(.29,.68,.41*chip+.27*flow+.22*tooth+.26*l+.10*contact.g);
            vec3 oxide=mix(vec3(.033,.016,.008),vec3(.151,.058,.019),tooth);
            base=mix(base,oxide*(.33+1.94*l),iron);
            base*=1.-.49*contact.r-.20*iron;
            bump+=contact.g*.016*(tooth-.5)-contact.r*.022;
        }
        ao = pow(max(.1,grain.cavity),2.6);
        slope = grain.slope*(rock?1.15:1.27);
        rough = max(.82,grain.rough);
        bump *= .52;
    } else {
        float patina = clamp(.62*coarse+.30*chip+.08*runoff+.28*(wear-.41),0.,1.);
        bool interior=uRoomId>0;
        bool broad=(!interior && (shell || promenade || deck) && P.z>45. && P.z<149.);
        vec2 tile=deck ? P.xz : P.zy+vec2(.33*P.x,0.);
        float paintLayer=(shell||interior)?3.:1.;
        float freq=interior?.377:(promenade?.37:(shell?.34:.48));
        vec3 co=P+vec3(4.2,1.9,.34),cp=P+vec3(1.82,.0,1.43);
        SamplePBR oxidation,paint;
        if(broad) {
            oxidation=patchSurvey(co,n,0.,.65,dx,dy,tile*.52+13.6);
            paint=patchSurvey(cp,n,paintLayer,freq,dx,dy,tile*.29+15.7);
        } else {
            oxidation=readSurvey(co,n,0.,fringe?1.55:.65,dx,dy);
            paint=readSurvey(cp,n,paintLayer,freq,dx,dy);
        }
        float scale = dot(paint.base,vec3(.24,.62,.14));
        float pore = dot(oxidation.base,vec3(.36,.47,.17));
        SamplePBR flakes=readSurvey(P+vec3(.32,1.25,3.93),n,0.,2.07,dx,dy);
        float pit=dot(flakes.base,vec3(.41,.42,.17));
        float chipMask=clamp(.46+3.9*(pit-.078)+1.12*(.86-flakes.cavity),0.,1.);
        float scaleMask=clamp((scale-.035)*2.5,0.,1.);
        float oxide = smoothstep(.386,.612,patina+1.3*(pore-.071)+.65*(1.-paint.cavity)
                 +.065*(runoff-.5)+.43*(chipMask-.45)+.135*(scaleMask-.36));
        if(fringe) oxide=.98;
        if(kind==KIND_SHACKLE) oxide=.28+.5*oxide;
        // Most steel under water is masked by oxide. Only sparse broken
        // surfaces retain a metal response. Cast cable gear is darker.
        vec3 cold = mix(vec3(.009,.014,.018),vec3(.049,.053,.048),smoothstep(.25,.72,coarse));
        cold *= clamp((shell?scale:mix(scale,pore,.66))/(shell?.142:.067),.26,2.24);
        vec3 warm = oxidation.base*vec3(.94,1.02,1.27);
        warm *= .53 + .87*smoothstep(.33,.74,chip+.18*runoff);
        warm = mix(warm,flakes.base*vec3(1.37,.98,.69),.26+.16*close);
        cold = mix(cold,cold*vec3(.60,.79,.67),.61*chipMask);
        vec3 oxidized = mix(cold,warm,oxide);
        if(castIron || tube) {
            float carbon=smoothstep(.21,.79,.60*patina+.40*scaleMask);
            vec3 black=vec3(.011,.009,.008)*(.33+8.7*pit+.56*scaleMask);
            vec3 bloom=vec3(.096,.045,.022)*(.23+6.2*pore+.36*chipMask);
            oxidized=mix(black,bloom,smoothstep(.29,.85,carbon+.52*(chipMask-.41)));
        }
        float raw = (1.-oxide)*paint.metal*(.09+.25*smoothstep(.42,.74,chip));
        float stability = mix(.88,1.0,zone);
        if(fringe) {
            base=mix(base*.78,oxidized*1.55,.47);
            base*=(.52+.49*chip)*vec3(1.,.83,.67);
            if (uRoomId==4) {
                float scale=clamp(.27+.58*wear+.36*patina,.25,1.);
                base=mix(cold,base,scale)*vec3(.73,.78,.84);
            }
        } else if(deck) {
            // Distinguish waterlogged plank remnants, exposed fasteners,
            // and cracked steel through patchy deposits on the deck.
            float darkLine=fract(P.x/.127);
            float line=1.-smoothstep(.025,.15+min(.35,(abs(dx.x)+abs(dy.x))/.127),min(darkLine,1.-darkLine));
            float stagger=hash11(floor(P.x/.127)*3.42);
            float end=abs(fract(P.z*.19+stagger)-.5);
            float joint=1.-smoothstep(.001,.005+(abs(dx.z)+abs(dy.z))*.19,end);
            float remains=smoothstep(.24,.65,fbm2(P.xz*vec2(.84,.20)+5.,3));
            vec3 pine = mix(vec3(.019,.014,.011),vec3(.091,.064,.037),.56*stagger+.44*chip);
            pine*=.57+5.4*pore;
            if(timber) {
                pine=mix(vec3(.028,.012,.005),vec3(.163,.096,.051),wear);
                pine*=.41+5.1*pore+.41*vnoise2(P.xz*vec2(79.,3.6));
                pine*=.53+.55*chipMask;
                line=0.; joint=0.; remains=1.;
            }
            base=mix(oxidized,pine,remains)*(.78+.42*coarse);
            base*=1.-.58*max(line,joint)*remains*(.25+.75*close);
            bump-=.005*joint*remains;
        } else {
            base = mix(base*mix(.57,.86,oxide),oxidized,(shell?.84:.79)*stability*(1.-aperture));
            if(kind==KIND_SHACKLE) base*=.57;
            if(castIron) {
                float exposure=smoothstep(.27,.76,.53*wear+.24*runoff+.33*chip);
                base=mix(base,oxidized,.74-.19*exposure)*(.66+.62*chipMask);
                base=mix(base,warm*vec3(.69,.67,.53),.24*exposure);
            }
            if(tube) base=mix(base,oxidized,.63)*(.65+.42*chipMask);
            if (promenade) {
                // A uniform 2 m repeat reads as painted wallpaper along
                // the broadside. Break it up in metres along the length,
                // with weeping seams and bands sheltered by the sills.
                vec2 wall=abs(n.z)>abs(n.x) ? P.xy+vec2(31.,0.) : P.zy+vec2(P.x<0.?13.15:0.,0.);
                wall+=vec2(.058*chip+.13*coarse,.17*chip);
                float leak=fbm2(vec2(wall.x*5.32+.33*chip+.45*coarse,wall.y*.42+.45*chip),3);
                float scrape=fbm2(wall*vec2(.29,.52)+vec2(.42*chip,.6*coarse),3);
                float pock=.47*chipMask+.53*scaleMask;
                float flake=smoothstep(.34,.82,.32*pock+.47*scrape+.22*leak+.15*runoff);
                float line=abs(fract((wall.x+1.37)/4.4)-.5)*4.4;
                float streak=smoothstep(.35,.85,.68*leak+.36*runoff+.21*flake);
                float stepY=abs(P.y-13.97);
                float ledge=min(stepY,min(abs(P.y-16.95),abs(P.y-19.77)));
                float seam=max(exp(-line*21.),exp(-ledge*18.));
                float scaleAge=fbm2(vec2(wall.x*.55+.39*coarse,wall.y*.67+.28*chip),3);
                float washed=exp(-ledge*1.47)*(.36+.64*streak);
                vec3 dark=vec3(.024,.023,.018)*(.37+5.86*pore+2.28*pit);
                vec3 sulfur=vec3(.177,.059,.018)*(.21+7.65*pore+1.6*pit);
                vec3 ochre=mix(dark,sulfur,smoothstep(.42,.86,.38*flake+.19*chip+.27*streak+.29*washed+.19*scrape));
                vec3 exposed=vec3(.113,.092,.067)*(.3+5.06*pore+.36*chipMask);
                float salt=smoothstep(.61,.89,.28*streak+.43*scrape+.29*pock+.23*chip);
                vec3 plate=mix(ochre,exposed,.43*salt*(1.-washed));
                plate=mix(plate,oxidation.base*vec3(.76,.67,.74),.22*flake);
                plate=mix(plate,paint.base*vec3(.49,.50,.51),.22*(1.-flake)*scrape);
                float bloom=smoothstep(.37,.72,.44*scaleAge+.22*coarse+.31*chip+.17*pock-.16*runoff);
                plate=mix(plate,mix(cold*vec3(.54,.62,.66),warm*.94,bloom),.52);
                float skin=smoothstep(.33,.73,.45*scaleAge+.18*chipMask+.34*scrape+.11*chip);
                plate*=.46+skin*1.09;
                base=mix(base,plate,.77+.17*flake);
                base*=clamp(.53+.35*scrape+.42*chip-.54*seam-.43*washed,.24,1.24);
                base*=(.62+.55*chipMask)*(.62+.94*coarse);
                bump+=.012*close*(.54*flake+.46*streak-.48*seam-.27);
            }
            if(iron && P.y>10.7 && s<34.) {
                base*=.67+.55*chipMask;
                if(P.y<13.13 && abs(P.x)>1.05 && n.y<.72) base*=.66+.20*chip;
            }
            if(shell) {
                float drop = (s<34.0?11.95-.014*s:9.904+.0025*(s-34.0))-P.y;
                float lip=mod(drop,1.83);
                float track = exp(-lip*(3.0+3.0*runoff))*(.30+.70*chip);
                base = mix(base,warm*(.75+.7*runoff),.64*track*(1.-aperture));
                base *= 1.-.38*exp(-min(lip,1.83-lip)*31.);
                float plate=floor(drop/1.83);
                float joints=s/9.14+hash11(plate*7.31+2.);
                float bay=floor(joints);
                float joint=min(fract(joints),1.-fract(joints))*9.14;
                base*=1.-.47*exp(-joint*46.);
                float seamWash=exp(-lip/.91)*smoothstep(.32,.85,chip*.51+.52*runoff);
                base=mix(base,warm*vec3(.75,.89,.76),seamWash*.59);
                base*=.83+.31*mix(chipMask,pore*6.,.62);
                float salt=hash11(14.15*bay+8.64*plate);
                base*=.76+.41*salt;
                // Dull iron, with much of the upper plating lost under
                // coarse, dark mineral skins and pale accretions.
                float flake=clamp(.38*scaleMask+.34*chipMask+.22*chip+1.2*pore,0.,1.);
                float blister=smoothstep(.40,.80,flake+.28*track-.063*lip);
                vec3 crust=vec3(.067,.031,.014)*(.35+6.3*pore+2.2*pit);
                base=mix(base,crust,.41*blister+.13*track);
                base*=vec3(.97,.90,.78)*(.76+.40*flake);
                base=mix(base,vec3(dot(base,vec3(.26,.60,.14))),.11);
                if(P.z>48. && P.z<146. && abs(P.x)>8.) {
                    vec2 wall=P.zy+vec2(17.*sign(P.x)+.27*chip+.6*coarse,.13*chip);
                    float stain=fbm2(wall*vec2(.16,.22)+14.7,3);
                    float band=fbm2(wall*vec2(.55,.23)+.41*stain,3);
                    float bleed=fbm2(wall*vec2(4.31,.27)+.58*band,3);
                    float run=smoothstep(.31,.76,.43*stain+.57*bleed+.21*track);
                    float scaleAge=smoothstep(.32,.71,.38*stain+.31*band+.21*chip+.15*blister);
                    float fan=1.-smoothstep(1.6,10.7,abs(P.z-(P.x>0.?128.4:94.5)));
                    float sediment=1.-smoothstep(1.,5.36,P.y-1.61*fan-1.38*band);
                    vec3 dark=mix(vec3(.013,.016,.014),vec3(.059,.037,.021),run);
                    vec3 tint=mix(dark,vec3(.11,.048,.020),scaleAge);
                    tint*=.37+.8*chipMask+2.*pore;
                    tint*=.63+.6*coarse+.26*blister;
                    float mask=smoothstep(48.,56.,P.z)*(1.-smoothstep(141.,146.,P.z));
                    vec3 worn=mix(base*.77,tint,.37+.32*band);
                    worn*=.49+.32*run+.31*scaleAge;
                    worn=mix(worn,vec3(.022,.018,.014)*(.36+1.21*chip),.68*sediment);
                    float edge=min(lip,1.83-lip);
                    worn*=1.-.38*exp(-edge*17.)-.32*exp(-joint*23.);
                    base=mix(base,worn,mask);
                    bump+=close*mask*.009*(run+.37*scaleAge-.63);
                }
                base *= 1.-.62*aperture;
            }
        }
        ao=mix(paint.cavity,oxidation.cavity,oxide);
        ao=clamp(ao*ao*ao,.22,1.);
        slope=mix(paint.slope*(shell?6.5:1.4),oxidation.slope*2.55,oxide);
        slope+=oxidation.slope*1.16+flakes.slope*(1.88*close+.52);
        if(shell || promenade) slope+=flakes.slope*(1.25*close+.73);
        ao*=clamp(.84+.52*chipMask,.59,1.)*clamp(flakes.cavity*flakes.cavity,.29,1.);
        rough=mix(rough,clamp(mix(paint.rough,oxidation.rough,oxide)+.055-.22*raw,.42,.96),.9*(1.-aperture));
        f0=mix(f0,.024+.074*raw,.86*(1.-aperture));
        if(castIron) {
            rough=.91; f0=.012;
            slope+=flakes.slope*2.45;
        }
        if(tube) { rough=.937; f0=.009; }
        if(promenade) { rough=mix(.77,.96,chipMask); f0=.012; }
        // A second, oblique stratum breaks the four-metre repeat on
        // broad steel at a shallow viewing angle. It also carries the
        // small-scale relief on pieces that have fallen into the mud.
        bool flank=(shell || iron) && abs(P.x)>9. && P.y>6. && P.y<19.9;
        bool debris=iron && abs(P.x)>14. && P.y<6.5;
        bool upper=(iron || timber || deck) && P.y>16. && P.y<27.;
        if(!interior && P.z>52. && P.z<145. && (flank || debris || upper || promenade)) {
            float width=length(dx)+length(dy);
            float fineFade=1.-smoothstep(.085,.21,width);
            mat3 rot=mat3(.764,0.,-.645,0.,1.,0.,.645,0.,.764);
            SamplePBR scale2=readSurvey(rot*P+vec3(1.11,2.21,4.57),rot*n,0.,1.27,rot*dx,rot*dy);
            float flakes2=dot(scale2.base,vec3(.34,.53,.13));
            float tooth=clamp(1.41*(.97-scale2.cavity)+length(scale2.slope),0.,1.);
            vec2 face=vec2(P.z+.35*P.x,P.y+.12*P.x);
            // A change of normal on a bent plate must not translate the
            // sampling point by the ship's entire distance from the origin.
            // Sample a continuous volume across the wall and its folded lip.
            vec3 local=rot*(P-vec3(0.,12.,96.));
            float zone2=fbm3(local*vec3(.19,.27,.17)+vec3(.28*chip,.27*coarse,15.7),3);
            float pockets=fbm3(local*vec3(2.36,1.82,2.04)-.47*chip,3);
            float fine=fbm3(local*vec3(20.2,13.6,18.3)+vec3(pockets,zone2,.37),2);
            float ooze=fbm2(face*vec2(17.6,.81)+vec2(.7*chip+.47*pockets,.6*zone2),3);
            float stain=smoothstep(.35,.74,.31*zone2+.25*pockets+.27*ooze+.25*tooth+.18*runoff);
            float lichen=smoothstep(.34,.73,.55*pockets+.26*tooth+.16*chipMask+.21*fine);
            vec3 ironCore=mix(vec3(.012,.014,.012),vec3(.068,.041,.022),zone2);
            vec3 oxide2=mix(vec3(.045,.018,.009),vec3(.18,.072,.025),stain);
            vec3 skin=mix(ironCore,oxide2,smoothstep(.37,.71,.31*ooze+.36*stain+.4*pockets+.1*tooth));
            skin*=.26+3.8*flakes2+.36*fine+.15*tooth;
            float strata=smoothstep(.19,.78,zone2);
            float blend=flank?.66:(debris?.43:.38);
            if(kind==KIND_SHACKLE)skin*=.54;
            if(kind==KIND_ANCHOR && flank)skin*=vec3(.52,.38,.31);
            if(castIron)skin*=.73;
            if(deck) {
                skin=mix(vec3(.013,.014,.009),vec3(.079,.051,.031),.62*pockets+.38*zone2);
                blend=timber?.38:.42;
                if(timber)base*=vec3(.42,.34,.22)*(.60+.50*ooze);
            }
            base=mix(base,skin,blend*(1.-aperture));
            base*=mix(.76,1.18,strata)*(.62+.54*lichen);
            if(flank && abs(P.x)<14.35) {
                // The streaks start at the actual 2.2 m stagger of
                // C-deck scuttles and fan down the hull under the sill.
                float streaks=0.;
                for(int row=0;row<2;++row) {
                    float dz=(P.z-57.2-1.1*float(row))/2.2;
                    float down=11.9+1.2*float(row)-P.y;
                    float side=abs(fract(dz+.5)-.5)*2.2;
                    float lengthM=.75+2.31*hash11(floor(dz+.5)+3.11*float(row));
                    float smear=exp(-side*5.41)*exp(-abs(down)/lengthM);
                    streaks+=smear*smoothstep(.04,.27,down)*(.35+.97*ooze);
                }
                base=mix(base,oxide2*.58,.51*clamp(streaks,0.,1.));
                base*=1.-.48*clamp(streaks,0.,1.);
            }
            float dapple=clamp(.75+5.2*(flakes2-.071)+.47*(fine-.5),.22,1.73);
            base*=mix(1.,dapple,.47*fineFade+.19);
            slope+=transpose(rot)*scale2.slope*(.73+1.73*close);
            bump+=.006*fineFade*(fine-.54+.54*tooth+.31*ooze);
            if(iron || shell) {
                // Break out the edge of a lifted scale from its dark bed.
                // The same boundary drives height, mineral colour and AO.
                float field=.23*zone2+.28*pockets+.20*ooze+.17*fine+.18*chipMask+
                            .28*(flakes2-.079)+.053*(wear-.4);
                float feather=.032+.27*clamp(width,0.,.4);
                float lift=smoothstep(.557-feather,.557+feather,field);
                float edge=1.-smoothstep(.008,.050+feather,abs(field-.565));
                float seam=1.-smoothstep(.001,.041+feather,abs(field-.514));
                float ironAge=smoothstep(.29,.76,.34*zone2+.29*pockets+.24*tooth+.21*ooze);
                float grade=(1.-aperture)*(flank?.79:.69)*(.42+.58*close);
                vec3 reds=mix(vec3(.045,.014,.004),vec3(.165,.046,.012),ironAge);
                vec3 cap=reds*(.41+4.37*flakes2+.28*chipMask+.32*fine);
                vec3 under=vec3(.016,.012,.010)*(.52+7.81*pore+.38*pockets);
                vec3 peeled=mix(under,cap,lift);
                peeled*=1.-.53*seam;
                peeled+=vec3(.035,.010,.003)*edge*(.27+ironAge);
                base=mix(base,peeled,grade*(.26+.38*edge));
                ao*=1.-grade*.32*seam;
                bump+=grade*fineFade*(.008*lift-.004*seam+.004*edge+.0017*chipMask);
                f0=mix(f0,.009+.007*(1.-lift),grade);
                if(promenade) {
                    // Irregular islands of old paint survive between fasteners.
                    // Reuse the filtered scale sample so colour, the raised
                    // edge and its contact shadow break up together at distance.
                    float rind=.31*zone2+.21*pockets+.18*chipMask+.14*tooth+
                               .11*coarse+.21*flakes2+.13*fine-.1*ooze;
                    float erode=smoothstep(.467-feather,.579+feather,rind);
                    float rim=1.-smoothstep(.003,.033+feather,abs(rind-.514));
                    float depth=smoothstep(.18,.81,.61*pockets+.17*chip+.24*zone2);
                    vec3 coal=vec3(.012,.011,.010)*(.54+3.1*flakes2+.45*fine);
                    vec3 mineral=vec3( .128,.091,.062)*(.35+3.8*pore+.39*chipMask);
                    vec3 oxideBed=mix(coal,mix(oxide2*.76,mineral,depth),erode);
                    base=mix(base,oxideBed,.84*grade);
                    base*=1.-.35*rim*grade;
                    bump+=grade*(.004*erode-.005*rim);
                }
                slope+=grade*(flakes.slope*.82+oxidation.slope*1.23);
            }
            rough=clamp(rough+.045*tooth,.62,.985);
        }
        // A tube sheet has a dark mill-scale core and a much rougher
        // bloom around the three forged rims. Its UVs are metres in
        // that sheet's own frame, while water stains run straight down.
        float bay = smoothstep(137.,142.,P.z)*(1.-smoothstep(149.,154.,P.z)) *
                    (1.-smoothstep(13.,17.,abs(P.x)));
        if(bay>0. && (iron || fringe || deck)) {
            float strand=P.x+P.z*.59;
            float leak=fbm2(vec2(strand*7.1+coarse*.65+.19*chip,.72*P.y),3);
            float tooth=smoothstep(.26,.82,.60*chipMask+.42*(1.-flakes.cavity)+.24*chip);
            float trace=smoothstep(.37,.80,.68*leak+.18*runoff+.23*tooth);
            float mineral=clamp(.45+3.7*pore+2.12*pit,.30,1.24);
            float cavity=clamp(flakes.cavity*oxidation.cavity,.36,1.);
            vec3 oxideSkin=mix(vec3(.046,.014,.006),vec3(.157,.057,.018),
                                smoothstep(.30,.80,trace*.40+tooth*.58+.12*coarse))*mineral;
            vec3 coal=mix(vec3(.007,.008,.009),vec3(.046,.036,.026),.67*coarse+.30*chipMask);
            vec3 corrosion=mix(coal,oxideSkin,smoothstep(.31,.85,.40*trace+.28*coarse+.39*tooth));
            float blend=.43;
            if(kind==KIND_FURNACE) {
                vec2 d=vec2(vUv.x-clamp(round(vUv.x/1.25),-1.,1.)*1.25,vUv.y-.30);
                float door=length(d*vec2(1.05,.96));
                float lip=min(abs(door-.57),abs(length(vUv)-2.21));
                float stain=exp(-lip*8.);
                float joint=exp(-lip*22.);
                float plume=exp(-abs(abs(d.x)-.41)*8.)*smoothstep(-1.89,-.50,d.y)*
                            (1.-smoothstep(-.48,-.05,d.y));
                float coarseScale=fbm2(vec2(P.x*1.91+P.z*1.21+.09*tooth,P.y*1.21),3);
                float age=.33*trace+.21*tooth+.21*coarse+.17*stain+.19*plume+.42*coarseScale;
                corrosion=mix(coal*mineral,oxideSkin,smoothstep(.29,.71,age));
                corrosion*=1.-.44*joint;
                corrosion*=.74+.53*smoothstep(-2.2,1.48,vUv.y);
                corrosion*=vec3(1.03,.92,.81)*(.69+.67*tooth);
                blend=.89;
                bump+=close*(.007*stain*tooth-.0039*joint);
                rough=clamp(.853+.12*tooth-.20*stain,.5,.978);
                f0=.017+.013*stain;
            } else if(fringe) {
                corrosion=mix(oxideSkin,vec3(.042,.018,.008),.24+.32*chip);
                blend=.74;
            } else if(kind==KIND_SHACKLE || tube) {
                corrosion*=.63;
                blend=.42;
            } else if(deck) {
                blend=.26;
            }
            base=mix(base,corrosion,bay*blend)*mix(1.,.62+.45*cavity,bay);
            slope+=flakes.slope*(2.75*bay*close);
            if(kind==KIND_FURNACE) {
                // Break up the cast surface at a scale finer than the rim,
                // without the stamped plate pattern from the intact decks.
                float pores=fbm2(P.xy*vec2(35.,43.)+vec2(P.z*30.,P.z*13.),2);
                base*=.39+.97*pores+.27*trace;
                bump+=.008*close*(pores-.5);
            }
            bump+=bay*close*(.006*tooth+.0037*trace);
        }
        // Broken, greasy scale on the winch cheeks, torn bridge and
        // fallen spar. Re-use the high-frequency oxide and cavity reads.
        if(well>0. && iron) {
            float tide=fbm3(P*vec3(.94,1.17,.76)+vec3(.51*chip,.21*coarse,3.7),2);
            float pinhole=clamp(2.6*(1.-flakes.cavity)+.46*length(flakes.slope),0.,1.);
            float rust=smoothstep(.354,.714,.27*coarse+.38*tide+.21*chip+
                                   .23*chipMask+.10*runoff+.12*pinhole);
            float score=smoothstep(.36,.73,.38*tide+.27*chip+.22*runoff+.24*scaleMask);
            float ash=smoothstep(.23,.67,.23*coarse+.37*score+.36*rust+.3*pinhole);
            vec3 ore=mix(vec3(.008,.010,.009),vec3(.071,.037,.013),rust);
            vec3 pitRed=mix(vec3(.040,.016,.008),vec3(.162,.054,.018),score);
            vec3 flake=mix(ore,pitRed,.57*ash);
            flake*=.26+4.8*pore+.49*chipMask+.46*pit;
            flake*=.6+.85*tide;
            flake*=1.-.48*pinhole;
            vec3 gray=vec3(.139,.112,.076)*(.26+3.76*pit+1.77*pore);
            flake=mix(flake,gray,.45*(1.-rust)*smoothstep(.29,.87,tide+pinhole*.3));
            if(kind==KIND_SHACKLE)flake*=.67;
            if(tube)flake*=.63;
            base=mix(base,flake,(promenade?.54:.71)*well);
            base*=1.-.48*contact;
            if(promenade && P.z>52.) {
                // Salt and mud track vertical rivet runs. The rolled
                // bridge edge sheds sediment much faster than a deck.
                float front=well*(1.-smoothstep(55.4,57.,P.z));
                float line=fbm2(vec2(11.7*P.x+.32*chip+.53*tide,.91*P.y),3);
                float tear=smoothstep(.33,.7,.31*line+.35*pinhole+.24*score+.23*rust);
                float lip=smoothstep(15.,18.,P.y);
                float track=exp(-6.*abs(fract((P.x+1.25)*.4)-.5));
                float run=exp(-abs(12.55-P.y)*.97)*track*(.25+1.23*line);
                base*=1.-front*(.11+.47*tear+.21*run);
                base=mix(base,ore*(.23+4.6*pore+pit*1.3),
                         front*(lip*.52+.14)*smoothstep(.36,.77,.24*coarse+.62*line+.18*pinhole));
                bump+=.011*close*front*(.62*line+.62*pinhole-.47);
            }
            slope+=well*(1.24*flakes.slope+oxidation.slope*.97);
            f0=mix(f0,.011,well*.93);
            rough=mix(rough,.947-.11*score,well);
            bump+=.007*well*close*(rust+.44*tide-.81*pinhole);
        }
        if(!fringe && aperture<.98) {
            // Nothing settles on a vertical or downward facing plate.
            // The exposed deck still needs the sediment map for erosion.
            SamplePBR grit=SamplePBR(vec3(0.),vec3(0.),1.,1.,0.);
            if(n.y>.31 || (deck && !timber)) grit=readSurvey(P,n,2.,.67,dx,dy);
            float gritL = dot(grit.base,vec3(.25,.58,.17));
            float deposit = smoothstep(.31,.89,n.y) * smoothstep(.35,.66,
                .43*coarse+.26*chip+.29*gritL+(deck?.022:.008)+.042*(1.-wear));
            deposit*=timber?.28:(deck?.68:(kind==KIND_SHACKLE?.29:.65));
            if(well>0. && promenade)deposit*=1.-.86*well;
            if(castIron) deposit*=.45;
            if(tube) deposit*=.32;
            vec3 dust=mix(vec3(.064,.046,.030),vec3(.235,.194,.143),smoothstep(.24,.74,coarse));
            dust*=.24+2.4*gritL;
            base=mix(base,dust,deposit);
            if(deck && !timber) base*=vec3(.61,.54,.40);
            if(uRoomId<=0 && P.z>55. && P.z<145. && P.y>16. && abs(P.x)<13.) {
                float crust=smoothstep(.35,.71,.53*coarse+.47*chip);
                if(deck && !timber) {
                    // Dark debris and pooled ochre collect in the torn margins.
                    float wash=fbm2(P.xz*vec2(.66,.28)+.42*crust,3);
                    float eroded=smoothstep(.34,.69,.55*wash+.23*crust+.22*gritL);
                    base=mix(base,vec3(.075,.048,.028)*(.28+2.26*gritL),eroded*.83);
                    base*=vec3(.87,.78,.63)*(.63+.48*wash);
                    slope+=grit.slope*(eroded*.77);
                }
                if(iron)base*=mix(vec3(.74,.64,.50),vec3(.97,.89,.80),crust);
            }
            if(deck && s>1. && s<33.) {
                // Wet material in the lee of the two windlass foundations.
                vec2 d=abs(vec2(abs(P.x)-1.61,s-15.75))-vec2(.961,1.1);
                float foot=length(max(d,0.));
                float channel=abs(abs(P.x)-(1.72+.56*smoothstep(7.35,14.75,s)));
                float seat=smoothstep(7.2,8.35,s)*(1.-smoothstep(14.5,15.6,s))*
                         exp(-max(0.,channel-.22)*5.);
                base*=1.-.61*max(exp(-foot*3.8),seat);
            }
            if(well>0. && n.y>.31) {
                // Silt obscures plank joints in patches, from damp grey
                // clay under a fitting to paler, coarser grains in its lee.
                float space=smoothstep(.31,.87,n.y);
                if(deck && P.y<10.) {
                    vec2 deckUV=P.xz*vec2(.56,.94)+.45*chip;
                    float tide=fbm2(deckUV+.39*coarse,3);
                    float rime=smoothstep(.354,.711,.33*coarse+.4*tide+.13*chip+
                                         .29*dustEdge+.23*gritL);
                    vec3 damp=vec3(.051,.042,.029)*(.28+1.81*gritL)*(.45+.73*coarse);
                    vec3 ooze=mix(damp,vec3(.14,.117,.079)*(.19+2.28*gritL),.58*rime);
                    float deep=smoothstep(.012,.118,P.y-bedY);
                    float clump=smoothstep(.33,.68,.41*coarse+.37*chip+.61*gritL);
                    ooze=mix(ooze,mix(vec3(.077,.057,.033),vec3(.201,.166,.113),clump)*
                             (.25+2.3*gritL)*(.47+.71*tide+.17*chip),deep);
                    float amount=well*mix(.21+.68*rime,.977,deep);
                    base=mix(base,ooze,amount);
                    base*=1.-.67*contact;
                    slope=mix(slope,grit.slope*1.44,amount);
                    bump+=.007*amount*(tide-.32);
                }
                if(iron) {
                    float ash=smoothstep(.36,.78,.45*chip+.32*coarse+.22*gritL+.14*chipMask);
                    float load=(promenade?.105:(tube?.17:.54))*well*space*ash;
                    base=mix(base,vec3(.165,.141,.102)*(.24+2.5*gritL),load);
                    slope=mix(slope,grit.slope,load);
                }
            }
            rough=mix(rough,.955,deposit);
            f0=mix(f0,.006,deposit);
            slope=mix(slope,grit.slope*.69,deposit);
            ao=mix(ao,grit.cavity*grit.cavity,deposit);
            bump*=1.-.41*deposit;
        }
    }
    if (uRoomId>0) {
        // The wreck interior has sheltered, dark hollow sections. Variation
        // in the age of the paint follows the actual wall joints and gravity.
        // Read high frequency chips from the scanned surfaces themselves.
        float y=P.y;
        float stainU=abs(n.x)>abs(n.z)?P.z:P.x;
        float rise=uRoomId==1 ? 2.30 : (uRoomId==2 ? 3. : 1.61);
        float baseLine=uRoomId==1 ? -1.15 : (uRoomId==2 ? 11. : (uRoomId==3?6.:(uRoomId==4?14.18:21.26)));
        float band=mod(y-baseLine,rise);
        float under=rise-band;
        float foot=clamp(exp(-max(0.,y-baseLine+.1)*1.79),0.,1.);
        float raking=fbm2(vec2(2.61*stainU+.32*coarse+.056*chip,.51*y),3);
        float aged=fbm3(P*vec3(.35,.5,.38)+vec3(3.1,1.4,2.3)+.81*raking,3);
        float relief=clamp(length(slope),0.,1.);
        float rust=clamp(1.3*base.r-.53*base.b,0.,.13)/.13;
        float lap=exp(-min(band,under)*19.);
        float leak=exp(-under*1.37)*smoothstep(.28,.73,raking+.23*runoff);
        float scratch=clamp(.32*chip+.34*aged+.18*runoff+.41*relief+.15*wear,0.,1.);
        if(iron) {
            // Large panels keep the remains of their original paint, with
            // much finer broken edges. A local mask prevents a rust pattern
            // running uninterrupted over a wall, a desk and its mechanisms.
            float side=(1.-smoothstep(.25,.92,abs(n.y)));
            vec3 lead=uRoomId==1 ? vec3(.029,.034,.032) :
                      uRoomId==2 ? vec3(.097,.102,.079) :
                      uRoomId==3 ? vec3(.024,.025,.020) : (uRoomId==4 ? vec3(.069,.054,.039) : vec3(.081,.090,.070));
            float patina=smoothstep(.32,.76,.30*chip+.38*runoff+.48*aged+.062*(wear-.52));
            vec3 finish=lead*(.23+patina*.95)*(.84+.46*raking);
            vec3 pitted=mix(vec3(.013,.007,.004),vec3(.119,.051,.021),smoothstep(.30,.76,scratch));
            pitted*=vec3(1.12,.88,.78)*(.46+.35*chip+rust*.95);
            float cutout=smoothstep(.48,.85,scratch+.23*leak+.13*rust+.09*foot+.06*lap);
            float drag=side*smoothstep(.48,.72,raking+.15*(chip-.32))*(.27+.67*leak);
            float peeled=clamp(cutout*(.35+.83*patina)+drag,0.,1.);
            vec3 wall=mix(finish,pitted,peeled);
            float w=kind==KIND_STEEL?.53:(tube?.28:.34);
            base=mix(base*vec3(.71,.71,.62),wall,w)*(.53+.65*aged);
            base*=1.-side*(.48*lap+.26*foot+.25*leak);
            bump+=.004*side*(.81*peeled-lap+.85*leak)*close;
            slope*=1.26;
            if(uRoomId==3) {
                // Coal blackens the lower boiler face and its access doors.
                float soot=smoothstep(.12,.76,aged-.2*chip+.13*runoff+.27*foot);
                base*=mix(vec3(1.32,1.36,1.29),vec3(.37,.42,.44),soot);
                if (kind==KIND_FURNACE) {
                    // Local metres on a tube sheet. Deposits collect around
                    // individual furnace seats and trickle down to the ash pits.
                    vec2 d=vUv-vec2(1.25*clamp(round(vUv.x/1.25),-1.,1.),.30);
                    float lip=abs(length(d*vec2(1.05,.96))-.578);
                    float fall=exp(-max(0.,-d.y-.4)*1.5)*(1.-smoothstep(-.58,-.22,d.y));
                    float drip=fbm2(vec2(14.*d.x+.21*chip+coarse,2.5*P.y)+P.zz,3);
                    float rivulet=fall*smoothstep(.30,.67,drip+.14*runoff);
                    float ring=exp(-lip*8.);
                    float bloom=smoothstep(.33,.75,.28*chip+.24*aged+.23*raking+
                              .11*relief+.23*ring+.15*runoff+.29*rivulet);
                    vec3 oxide=mix(vec3(.031,.012,.004),vec3(.179,.054,.013),drip);
                    vec3 old=mix(vec3(.006,.009,.011),vec3(.043,.046,.049),raking);
                    base=mix(base,mix(old,oxide,bloom)*(.35+.61*chip+.52*relief),.74);
                    base*=1.-.49*exp(-lip*28.);
                    bump+=close*(.004*rivulet+.009*ring-.004*soot);
                    f0=.016+.018*ring;
                    rough=.68+.27*clamp(bloom+.29*soot,0.,1.);
                }
                if(kind==KIND_SHACKLE) {
                    float scale=smoothstep(.53,.77,.45*runoff+.54*aged+.21*relief);
                    base=mix(base,vec3(.068,.055,.037),.48*scale);
                    rough=.63+.29*scale;
                    f0=.032;
                }
            }
            if (kind==KIND_SHACKLE) base*=.55+.23*chip;
            if (uRoomId==5 && tube) base*=.4;
            if(uRoomId==1 && !tube && kind==KIND_SHACKLE) base*=.67;
            if(uRoomId==1 && tube) {
                float corrosion=smoothstep(.42,.81,.37*chip+.39*runoff+.43*patina+.18*relief);
                vec3 paint=mix(vec3(.011,.021,.017),vec3(.028,.058,.044),aged);
                vec3 exposed=mix(vec3(.043,.016,.005),vec3(.18,.057,.018),chip);
                base=mix(base,mix(paint,exposed,corrosion),.71)*(.49+.49*chip);
                rough=.57+.31*corrosion;
                f0=.038-.016*corrosion;
                bump+=.0015*corrosion;
            }
            if(uRoomId==2 && kind==KIND_SHACKLE) base*=1.82;
            if(uRoomId==3) base*=1.+.52*smoothstep(10.15,11.1,y);
            // Real relief at two scales masks the broad value noise.
            // Rotate the projected sheet about Y so that its seams do not
            // coincide with the wall seams or the fastener rows.
            mat3 rot=mat3(.8183,0.,-.5748,0.,1.,0.,.5748,0.,.8183);
            SamplePBR fines=readSurvey(rot*P+vec3(2.,.65,4.57),rot*n,0.,1.12,rot*dx,rot*dy);
            float gr=dot(fines.base,vec3(.34,.57,.09));
            float granular=clamp(5.7*(gr-.074)+.78,0.17,1.95);
            float tooth=clamp(1.72*(.92-fines.cavity)+length(fines.slope),0.,1.);
            vec2 paper=vec2(P.x*.87+P.z*.64,P.y)+.095*vec2(chip,aged);
            float freckles=fbm2(paper*vec2(29.,15.),2);
            float flaked=smoothstep(.37,.87,.36*freckles+.38*tooth+.7*raking+.13*runoff-.16*aged);
            float ageZone=fbm2(vec2(.455*P.z+.471*P.x+.47*coarse,y*.51+chip*.07),3);
            float lineU=fbm2(vec2(.812*stainU+.053*raking+.035*chip,y*.013),3);
            float weep=smoothstep(.42,.75,.26*chip+.32*lineU+.40*raking+.19*leak+.27*tooth);
            float cascade=side*clamp(.76*weep+.26*leak+.32*foot,0.,1.);
            vec3 streak=mix(vec3(.024,.013,.007),vec3(.136,.053,.019),min(1.,weep*flaked+.17*rust));
            vec3 metal=mix(lead*vec3(.66,.78,.78),vec3(.013,.013,.012),.32+.45*aged);
            metal=mix(metal,streak,smoothstep(.34,.93,flaked*.42+ageZone*.47+.53*cascade-.045));
            metal*=.32+1.14*ageZone;
            if(kind==KIND_STEEL) {
                base=mix(base,metal,uRoomId==2?.75:.68);
                base*=.82+.32*chip+.21*weep;
                float run=exp(-abs(under)*.44)*side;
                base*=1.-run*(.07+.22*lineU);
                if(uRoomId==3) {
                    float depth=abs(mod(P.z-103.05+4.,8.)-4.);
                    float shellMask=1.-smoothstep(.12,.18,depth);
                    base=mix(base,base*vec3(.52,.62,.77),shellMask*.71*(1.-smoothstep(10.35,10.93,y)));
                }
            }
            if (tube && uRoomId==1) {
                float scar=smoothstep(.50,.82,.55*tooth+.24*weep+.26*freckles+.37*ageZone);
                // Chipped, dull paint clinging to the curved mudguards
                // and the bonnet. Use the existing measured relief field.
                float patina=smoothstep(.28,.68,.28*freckles+.38*raking+.24*chip+.32*tooth);
                float tear=smoothstep(.34,.79,.46*tooth+.29*freckles+.17*runoff+.32*gr);
                vec3 paint=mix(vec3(.006,.011,.010),vec3(.016,.039,.032),aged);
                vec3 coat=mix(paint,.71*streak,patina);
                coat=mix(coat,vec3(.124,.046,.014)*(.52+1.7*gr),tear);
                base=mix(base,coat,.73+.21*scar);
                base*=.29+.54*chip+1.68*gr+.29*tooth;
                slope+=transpose(rot)*fines.slope*1.31;
                bump+=.0036*close*(tear+tooth-.50);
                rough=.82+.14*patina;
                f0=.012+.006*tear;
            }
            if(uRoomId==1 && y<.4 && n.y>.27) {
                // A porous grey layer builds above the folded sheet, not
                // on its underside. Leave narrow paint islands visible.
                float crust=smoothstep(.32,.66,.32*freckles+.31*chip+.25*ageZone+.21*tooth);
                // Ridges on a buckled guard shed silt. The chipped
                // enamel retains streaks in the protected depressions.
                float trough=smoothstep(.26,.73,.46*tooth+.34*weep+.36*relief+.18*chip);
                float ooze=smoothstep(.27,.81,n.y)*(.18+.67*crust);
                if(tube) {
                    ooze*=.32+.64*trough;
                    base*=.61+.42*tooth+.38*chip;
                    base=mix(base,vec3(.067,.024,.012),.45*tooth*weep);
                }
                vec3 clay=mix(vec3(.044,.036,.021),vec3(.132,.110,.075),crust);
                base=mix(base,clay*(.23+3.52*gr+.22*chip),ooze);
                rough=mix(rough,.96,ooze);
                f0=mix(f0,.006,ooze);
                bump+=.0027*close*crust;
            }
            if(kind==KIND_SHACKLE) base=mix(base,metal*.69,.44*side);
            slope+=transpose(rot)*fines.slope*2.6;
            base*=mix(1.,granular,close*.56+.35)*clamp(fines.cavity*1.17,.34,1.);
            bump+=close*(.0042*(freckles-.42)+.0057*tooth+.003*weep);
            rough=clamp(rough+.035-.12*lap+.06*tooth,.56,.99);
        }
        if(uRoomId==5 && !deck && !drift) {
            float low=1.-smoothstep(21.12,21.89,P.y);
            float stain=fbm3(P*vec3(3.4,1.1,4.7)+chip*.43,2);
            float dent=smoothstep(.33,.94,.62*stain+.26*runoff+.37*chip+.17*low);
            vec3 rust=mix(vec3(.012,.011,.008),vec3(.085,.031,.008),dent);
            base=mix(base*vec3(.72,.79,.83),rust,.38*dent);
            base*=.86+.51*stain;
            bump+=.0009*(dent-.5);
        }
        if(rock && uRoomId==1 && wear<.45) {
            // Oil-darkened canvas parcels, with two intersecting yarns.
            float twill=.5+.25*sin(300.*P.y)+.25*sin(364.*(P.x+P.z));
            base=mix(vec3(.019,.013,.008),vec3(.114,.079,.039),aged*(.54+.5*chip));
            base*=.43+.75*chip+.29*twill*close;
            rough=.98; f0=.006;
            bump*=.42;
        }
        if(uRoomId==4 && drift) {
            vec2 uv=vec2(115.30-P.z,P.x-6.42);
            float rot=fbm3(P*vec3(2.31,3.87,2.75)+1.4,3);
            float mould=smoothstep(.27,.71,.35*rot+.27*chip+.34*raking+.13*relief);
            vec2 buried=abs(vec2(dot(uv-vec2(.019,1.683),vec2(.705,.709)),
                dot(uv-vec2(.019,1.683),vec2(-.709,.705))))-vec2(.40,.231);
            float wood=exp(-14.*length(max(buried,0.)));
            float shade=exp(-4.5*length(max(abs(uv-vec2(.84,.69))-vec2(.96,.50),0.)));
            float path=smoothstep(.29,.81,.38*mould+.33*rot+.34*aged+.16*foot);
            float loose=fbm3(P*21.,2);
            float shell=smoothstep(.63,.86,loose+.18*chip);
            base*=mix(vec3(.91,.86,.75),vec3(.41,.29,.19),path);
            base*=.64+.73*loose+.21*shell;
            bump+=.0024*loose+.0013*shell;
            base*=1.-.39*max(wood,shade);
            bump+=.012*close*(rot-.42)+.0011*path;
            f0=.006; rough=.96;
        }
        if (drift && uRoomId==1) {
            vec2 origin=P.xz-vec2(.2,48.);
            vec2 car=mat2(.829,.559,-.559,.829)*origin;
            float seat=length(car/vec2(1.34,2.18));
            float embankment=abs(P.x)*.14+abs(P.z-44.)*.032;
            float filth=clamp(.82-.68*seat+.57*embankment+.35*raking-.18*chip,0.,1.);
            base*=vec3(.96,.81,.68)*(.89-.47*filth);
            base*=.49+.89*aged;
            vec2 delta=abs(car-vec2(0.,.026))-vec2(.70,.976);
            float contact=length(delta/vec2(.174,.352));
            float radius=smoothstep(.31,1.27,seat+.22*(chip-.45));
            float leak=exp(-length((car-vec2(.217,-1.14))/vec2(.47,.63)));
            base*=.47+.53*radius;
            base*=1.-.62*exp(-1.71*contact);
            base=mix(base,vec3(.027,.012,.003),.74*leak);
            float axle=abs(length(car-vec2(1.22,.25))-.417);
            base*=1.-.385*exp(-axle*18.);
            float crushed=fbm2(vec2(P.x*12.+P.z*.74,P.z*9.15),2);
            bump+=.013*close*crushed;
            rough=.97;
        }
        if (deck) {
            base*=uRoomId==5 ? vec3(1.,.83,.58) : vec3(.66,.76,.60);
            if(timber) {
                vec2 uv=abs(n.x)>.72 ? vec2(P.z,P.y) : (abs(n.z)>.72?vec2(P.x,P.y):P.zx);
                if(uRoomId==5) uv=abs(n.y)>.63?P.zx:P.yx;
                float split=fbm2(vec2(uv.x*36.+.85*coarse,uv.y*2.6+chip*.32),3);
                vec3 fibre=mix(vec3(.017,.008,.003),vec3(.128,.065,.026),split);
                float decay=smoothstep(.32,.74,.44*chip+.29*aged+.40*relief);
                base=mix(base*vec3(.59,.42,.34),fibre,.36+.33*wear);
                base*=.61+1.01*aged-.31*decay;
                base*=.43+.67*chip+.48*runoff;
                if(uRoomId==1) {
                    float softRot=smoothstep(.33,.77,.28*chip+.28*aged+.4*runoff+.23*relief);
                    vec3 oak=mix(vec3(.019,.01,.004),vec3(.107,.055,.022),split);
                    base=mix(base,oak,.62)*(.766-.41*softRot);
                    bump+=.0015*softRot;
                }
                if(uRoomId==2) {
                    float channel=fbm2(uv*vec2(53.,3.1)+vec2(1.37*aged,2.4*runoff),3);
                    float openPore=smoothstep(.33,.78,.47*channel+.32*chip+.36*runoff+.18*relief);
                    float peeled=smoothstep(.412,.75,.62*aged+.31*runoff+.16*chip);
                    vec3 top=mix(vec3(.033,.019,.008),vec3(.115,.052,.018),channel);
                    base=mix(base*vec3(.54,.42,.29),top,.36);
                    base=mix(base,vec3(.009,.015,.011),.67*peeled);
                    base*=1.-.57*openPore;
                    bump+=.0028*openPore*close;
                }
                if(uRoomId==4) {
                    // Fine cut grain under the darker waterline of each panel.
                    vec2 wood=abs(n.y)>.65 ? P.zx : vec2(P.z+.42*P.x,P.y);
                    vec2 axis=P.y<15.21 && P.x>6.7 ? wood.yx : wood;
                    float fibreLine=fbm2(axis*vec2(81.,4.2)+vec2(.67*chip+1.1*aged,.32*raking),3);
                    float veins=smoothstep(.41,.71,fibreLine+.1*split);
                    float floorMould=1.-smoothstep(.05,.51,y-baseLine+.12*chip);
                    float wilt=smoothstep(.31,.81,.46*aged+.37*raking+.31*chip+.43*floorMould);
                    vec3 oak=mix(vec3(.019,.008,.0038),vec3(.094,.037,.011),veins);
                    oak*=.54+.59*chip;
                    base=mix(base,oak,.51);
                    base=mix(base,vec3(.012,.014,.009),wilt*.56)*(.53+.65*split);
                    base*=1.-floorMould*.30;
                    bump+=.0016*veins;
                }
                if(uRoomId==5) {
                    float index=uv.x/.177;
                    float line=min(fract(index),1.-fract(index));
                    float groove=1.-smoothstep(.005,.049+min(.07,(length(dx)+length(dy))*4.),line);
                    float scar=fbm3(P*vec3(2.19,6.1,7.2)+1.13*chip,3);
                    float husk=smoothstep(.28,.68,.32*scar+.36*aged+.37*chip+.18*relief);
                    vec3 dark=mix(vec3(.006,.007,.005),vec3(.081,.038,.012),split);
                    vec3 waterlog=mix(dark,vec3(.015,.021,.017),.68*husk);
                    base=mix(base*.51,waterlog,.69);
                    base*=.73+.33*hash11(floor(index));
                    bump+=.0015*(scar-.5);
                    base*=1.-.61*groove;
                    bump-=.002*groove;
                }
                bump+=.002*split*close;
                f0=.012; rough=.91;
            }
        }
    }
    base*=mix(1.,ao,.93);
    vec3 baseN=normalize(mix(n,N,.47));
    N=normalize(baseN+slope*(.55+.60*close)*(1.-aperture));
}
