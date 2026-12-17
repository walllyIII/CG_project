// Linear, material-aware weathering. World coordinates in metres. The
// derivatives are taken before any material-dependent texture lookups.
uniform sampler2DArray uSurveyColor;   // sRGB albedo (decoded by GL) + roughness
uniform sampler2DArray uSurveyRelief;  // normal.xy, AO, metal
uniform int uSurveyReady;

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
    bool castIron=kind==KIND_ANCHOR;
    bool tube=kind==KIND_RAIL;
    bool iron = kind==KIND_STEEL || kind==KIND_SHACKLE || castIron || tube;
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
        ao = pow(max(.1,grain.cavity),2.6);
        slope = grain.slope*(rock?1.15:1.27);
        rough = max(.82,grain.rough);
        bump *= .52;
    } else {
        float patina = clamp(.62*coarse+.30*chip+.08*runoff+.28*(wear-.41),0.,1.);
        SamplePBR oxidation = readSurvey(P+vec3(4.2,1.9,.34),n,0.,fringe?1.55:.65,dx,dy);
        SamplePBR paint = readSurvey(P+vec3(1.82,.0,1.43),n,shell?3.:1.,shell?.34:.48,dx,dy);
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
                base *= 1.-.62*aperture;
            }
        }
        ao=mix(paint.cavity,oxidation.cavity,oxide);
        ao=clamp(ao*ao*ao,.22,1.);
        slope=mix(paint.slope*(shell?6.5:1.4),oxidation.slope*2.55,oxide);
        slope+=oxidation.slope*1.16+flakes.slope*(1.88*close+.52);
        if(shell) slope+=flakes.slope*(1.25*close+.73);
        ao*=clamp(.84+.52*chipMask,.59,1.)*clamp(flakes.cavity*flakes.cavity,.29,1.);
        rough=mix(rough,clamp(mix(paint.rough,oxidation.rough,oxide)+.055-.22*raw,.42,.96),.9*(1.-aperture));
        f0=mix(f0,.024+.074*raw,.86*(1.-aperture));
        if(castIron) {
            rough=.91; f0=.012;
            slope+=flakes.slope*2.45;
        }
        if(tube) { rough=.937; f0=.009; }
        if(!fringe && aperture<.98) {
            SamplePBR grit=readSurvey(P,n,2.,.67,dx,dy);
            float gritL = dot(grit.base,vec3(.25,.58,.17));
            float deposit = smoothstep(.31,.89,n.y) * smoothstep(.35,.66,
                .43*coarse+.26*chip+.29*gritL+(deck?.022:.008)+.042*(1.-wear));
            deposit*=timber?.28:(deck?.68:(kind==KIND_SHACKLE?.29:.65));
            if(castIron) deposit*=.45;
            if(tube) deposit*=.32;
            vec3 dust=mix(vec3(.064,.046,.030),vec3(.235,.194,.143),smoothstep(.24,.74,coarse));
            dust*=.24+2.4*gritL;
            base=mix(base,dust,deposit);
            if(deck && !timber) base*=vec3(.61,.54,.40);
            if(deck && s>1. && s<33.) {
                // Wet material in the lee of the two windlass foundations.
                vec2 d=abs(vec2(abs(P.x)-1.61,s-15.75))-vec2(.961,1.1);
                float foot=length(max(d,0.));
                float channel=abs(abs(P.x)-(1.72+.56*smoothstep(7.35,14.75,s)));
                float seat=smoothstep(7.2,8.35,s)*(1.-smoothstep(14.5,15.6,s))*
                         exp(-max(0.,channel-.22)*5.);
                base*=1.-.61*max(exp(-foot*3.8),seat);
            }
            rough=mix(rough,.955,deposit);
            f0=mix(f0,.006,deposit);
            slope=mix(slope,grit.slope*.69,deposit);
            ao=mix(ao,grit.cavity*grit.cavity,deposit);
            bump*=1.-.41*deposit;
        }
    }
    if(uRoomId>0) {
        // Enclosed structural steel reads differently from exposed shell.
        // Soot on machinery, grey-green old paint, wood on the radio desk.
        if(iron) {
            float haze=smoothstep(.27,.74,.42*coarse+.36*chip+.22*runoff+.12*(wear-.50));
            vec3 oldPaint=mix(vec3(.017,.027,.029),vec3(.085,.094,.076),haze);
            float loss=smoothstep(.37,.76,.30*wear+.31*chip+.32*coarse+.20*runoff);
            if (kind==KIND_STEEL)
                base=mix(oldPaint*(.54+.75*chip),base,loss*.64+.23);
            if (uRoomId==3 && kind==KIND_SHACKLE) {
                // Black steam pipes have a thin, uneven band of pale scale.
                float scale=smoothstep(.32,.76,.59*runoff+.41*coarse);
                base=mix(base,vec3(.049,.055,.043),.27*scale);
                rough=.65+.28*scale;
                f0=.038;
            }
            if(uRoomId==1 && tube) base=mix(base,vec3(.018,.025,.016),.52*chip);
            if(uRoomId==2 && kind==KIND_STEEL && abs(n.y)<.52) {
                // Oxide collects beneath surviving wall panels.
                float rail=abs(fract((P.y-.05)/3.)-.5);
                base*=.76+.29*smoothstep(.02,.45,rail);
            }
            base*=uRoomId==3 ? vec3(.54,.60,.65) : vec3(.75,.86,.83);
            rough=clamp(rough+.045,.55,.96);
        }
        if(deck) {
            base*=uRoomId==5 ? vec3(1.,.80,.59) : vec3(.67,.84,.88);
            if(timber) {
                vec2 uv = abs(n.x)>.63 ? vec2(P.z,P.y) : vec2(P.y+P.x,P.z);
                float grain=fbm2(uv*vec2(38.,2.3)+chip*.4,2);
                base=mix(base,vec3(.128,.063,.024)*(.18+1.24*grain),.43+.24*wear);
            }
            if (uRoomId==2 && !timber) base=mix(base,vec3(.046,.035,.021)*(.32+1.2*chip),.42);
        }
    }
    base*=mix(1.,ao,.93);
    vec3 baseN=normalize(mix(n,N,.47));
    N=normalize(baseN+slope*(.55+.60*close)*(1.-aperture));
}
