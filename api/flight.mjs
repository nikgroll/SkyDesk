// Password-free read-only preview. Fixed upstreams, no paid credentials.
// Limits below are per warm function instance, not distributed hard quotas.
const ipLimits=new Map(),routeCache=new Map(),recent=new Map();
const fallbackLimits=new Map();let windowStart=Date.now(),calls=0,lastPrimary=0,lastFallback=0;
function reply(res,status,data){res.setHeader('Cache-Control','private, no-store');return res.status(status).json(data);}
function distance(lat,lon,a){const r=Math.PI/180,h=Math.sin((a.lat-lat)*r/2)**2+Math.cos(lat*r)*Math.cos(a.lat*r)*Math.sin((a.lon-lon)*r/2)**2;return 12742*Math.asin(Math.sqrt(Math.max(0,Math.min(1,h))));}
const num=n=>typeof n==='number'&&Number.isFinite(n);
function airportPoint(a){const lat=a?.latitude,lon=a?.longitude;return num(lat)&&num(lon)&&Math.abs(lat)<=90&&Math.abs(lon)<=180?{lat,lon}:null;}
function bearing(a,b){const r=Math.PI/180,dl=(b.lon-a.lon)*r;return (Math.atan2(Math.sin(dl)*Math.cos(b.lat*r),Math.cos(a.lat*r)*Math.sin(b.lat*r)-Math.sin(a.lat*r)*Math.cos(b.lat*r)*Math.cos(dl))/r+360)%360;}
function angleDiff(a,b){return Math.abs(((a-b+540)%360)-180);}
function plausible(a,r){const o=airportPoint(r?.origin),d=airportPoint(r?.destination);if(!o||!d)return false;const leg=distance(o.lat,o.lon,d),left=distance(a.lat,a.lon,o),right=distance(a.lat,a.lon,d);if(!(leg>0&&left+right<=Math.max(leg*1.35,leg+150)))return false;const validAngle=n=>num(n)&&n>=0&&n<360;const hasTrack=validAngle(a.track);const hasTrueHeading=validAngle(a.true_heading)&&num(a.gs)&&a.gs>=120;
 if(!hasTrack&&!hasTrueHeading)return false;
 return hasTrack?(right<=80||angleDiff(a.track,bearing(a,d))<=65):angleDiff(a.true_heading,bearing(a,d))<=45;}
function checkedRoute(a,r,source){return r&&plausible(a,r)?{origin:r.origin,destination:r.destination,plausible:true,source}:null;}
const routeSetCache=new Map(),routeSetLimits=new Map(),standingCache=new Map();let standingLast=0,standingBlockedUntil=0;
function normalizeAirport(a){if(!a)return null;const lat=a.lat??a.latitude,lon=a.lon??a.lng??a.longitude;const code=String(a.iata||a.iata_code||a.icao||a.icao_code||'').toUpperCase();if(!num(lat)||!num(lon)||Math.abs(lat)>90||Math.abs(lon)>180||!/^[A-Z0-9]{3,4}$/.test(code))return null;return {iata_code:a.iata||a.iata_code||null,icao_code:a.icao||a.icao_code||null,municipality:typeof a.location==='string'?a.location:typeof a.municipality==='string'?a.municipality:'',name:typeof a.name==='string'?a.name:'',latitude:lat,longitude:lon};}
function parseRouteSet(rows,a,cs){
 const row=Array.isArray(rows)?rows.find(x=>String(x?.callsign||'').trim().toUpperCase()===cs):null;
 if(!row||!Array.isArray(row._airports)||row._airports.length!==2)return null;
 if(row.plausible===false||row.plausible===0||row.plausible==='false')return null;
 const candidate={origin:normalizeAirport(row._airports[0]),destination:normalizeAirport(row._airports[1])};
 return plausible(a,candidate)?candidate:null;
}
async function routeSet(a,cs,source='ADSB.im'){
 const key=source+'|'+String(a.hex||'')+'|'+cs,now=Date.now(),hit=routeSetCache.get(key);
 if(hit&&now-hit.at<(hit.route?180000:30000)&&(!hit.route||plausible(a,hit.route)))return {route:hit.route,status:hit.status+' (cached)',source};
 const last=routeSetLimits.get(source)||0;if(now-last<5000)return {route:null,status:'provider pacing',source};routeSetLimits.set(source,now);
 let route=null,status='no matching plausible route';
 const url=source==='ADSB.im'?'https://adsb.im/api/0/routeset':'https://api.adsb.lol/api/0/routeset';
 try{const response=await fetch(url,{method:'POST',headers:{Accept:'application/json','Content-Type':'application/json'},body:JSON.stringify({planes:[{callsign:cs,lat:a.lat,lng:a.lon}]}),signal:AbortSignal.timeout(3000),redirect:'error'});if(response.ok){route=parseRouteSet(await response.json(),a,cs);if(route)status='OK';}else status='HTTP '+response.status;}catch{status='network error or timeout';}
 routeSetCache.set(key,{at:now,route,status});if(routeSetCache.size>200)routeSetCache.delete(routeSetCache.keys().next().value);return {route,status,source};
}
// Direct public VRS standing-data JSON, independently of the routeset service.
function parseStandingRoute(row,cs){
 if(!row||String(row.callsign||'').trim().toUpperCase()!==cs||!Array.isArray(row._airports)||row._airports.length!==2)return null;
 const codes=String(row.airport_codes||'').toUpperCase().split('-');
 if(codes.length!==2||codes.some(c=>!/^[A-Z0-9]{4}$/.test(c)))return null;
 const origin=normalizeAirport(row._airports[0]),destination=normalizeAirport(row._airports[1]);
 if(!origin||!destination||origin.icao_code!==codes[0]||destination.icao_code!==codes[1])return null;
 return {origin,destination};
}
async function standingRoute(a,cs){
 const now=Date.now(),hit=standingCache.get(cs),source='VRS standing data';
 const result=(route,status)=>({route:route&&plausible(a,route)?route:null,status:route&&!plausible(a,route)?'rejected by position/track':status,source});
 if(hit&&now-hit.at<hit.ttl)return result(hit.route,hit.status+' (cached)');
 if(now<standingBlockedUntil||now-standingLast<5000)return {route:null,status:'provider pacing',source};
 standingLast=now;
 let route=null,status='no route',ttl=30000;
 try{
  const url='https://vrs-standing-data.adsb.lol/routes/'+encodeURIComponent(cs.slice(0,2))+'/'+encodeURIComponent(cs)+'.json';
  const res=await fetch(url,{headers:{Accept:'application/json'},signal:AbortSignal.timeout(3500),redirect:'error'});
  if(res.ok){route=parseStandingRoute(await res.json(),cs);status=route?'OK':'missing or invalid route';ttl=route?3600000:300000;}
  else{status='HTTP '+res.status;if(res.status===404)ttl=300000;if(res.status===429||res.status===403)standingBlockedUntil=now+300000;}
 }catch{status='network error or timeout';}
 standingCache.set(cs,{route,status,at:now,ttl});if(standingCache.size>400)standingCache.delete(standingCache.keys().next().value);
 return result(route,status);
}
// Verified ICAO identity overrides; never infer operator from a conflicting route record.
const aliases={CSW:{name:'Chair Airlines',operator:'Chair Airlines AG',iata:'CS',icao:'CSW'},ASL:{name:'Air Serbia',operator:null,iata:'JU',icao:'ASL'},BTI:{name:'airBaltic',operator:null,iata:'BT',icao:'BTI'}};
const airframeCache=new Map();
async function aircraftIdentity(a){
 const hex=String(a.hex||'').trim().toUpperCase(),reg=String(a.r||'').trim().toUpperCase();
 const key=/^[A-F0-9]{6}$/.test(hex)?hex:/^[A-Z0-9][A-Z0-9-]{1,14}$/.test(reg)?reg:null;
 if(!key)return null;
 const hit=airframeCache.get(key),now=Date.now();if(hit&&now-hit.at<(hit.aircraft?3600000:120000))return hit.aircraft;
 let aircraft=null;
 try{const res=await fetch('https://api.adsbdb.com/v0/aircraft/'+encodeURIComponent(key),{headers:{Accept:'application/json'},signal:AbortSignal.timeout(3500),redirect:'error'});if(res.ok){const v=(await res.json()).response?.aircraft;if(v&&(!reg||String(v.registration||'').toUpperCase()===reg)&&(!/^[A-F0-9]{6}$/.test(hex)||String(v.mode_s||'').toUpperCase()===hex))aircraft=v;}}catch{}
 airframeCache.set(key,{at:now,aircraft});if(airframeCache.size>150)airframeCache.delete(airframeCache.keys().next().value);return aircraft;
}
function resolveIdentity(a,r,airframe){
 const cs=String(a.flight||'').trim().toUpperCase().replace(/\s/g,''),prefix=/^[A-Z]{3}/.test(cs)?cs.slice(0,3):'';
 const known=Object.prototype.hasOwnProperty.call(aliases,prefix)?aliases[prefix]:null;
 const airline=r?.airline;
 const match=!!prefix&&String(airline?.icao||'').toUpperCase()===prefix;
 const identity=known?{...known}:match?{name:airline.name||cs,operator:null,iata:/^[A-Z0-9]{2}$/.test(String(airline.iata||'').toUpperCase())?String(airline.iata).toUpperCase():null,icao:prefix}:{name:cs||a.hex||'Unknown aircraft',operator:null,iata:null,icao:prefix||null};
 const flight=String(r?.callsign_iata||'').trim().toUpperCase().replace(/\s/g,'');
 identity.flightNumber=null; // ADSB callsign is not necessarily the scheduled flight number.
 identity.callsign=cs;
 identity.source=known?'verified ICAO override':match?'ADSBDB / callsign match':'callsign only';
 const ownerCode=String(airframe?.registered_owner_operator_flag_code||'').toUpperCase();
 const ownerName=String(airframe?.registered_owner||'').trim();
 const exactBaltic=String(a.r||'').toUpperCase()==='YL-ABR'&&(!a.hex||String(a.hex).toUpperCase()==='502D7C')&&a.t==='BCS3';
 // Use aircraft metadata rather than callsign alone for known wet-lease partners.
 const baltic=ownerCode==='BTI'||/^(air\s*baltic)(\s+corporation.*)?$/i.test(ownerName)||(!airframe&&exactBaltic);
 if(prefix==='ASL'&&baltic){
  return {...aliases.BTI,operator:null,secondary:'For Air Serbia',callsign:cs,flightNumber:null,source:airframe?'aircraft registry + documented wet lease':'verified airframe + documented wet lease'};
 }
 if(ownerCode&&ownerCode!==prefix&&Object.prototype.hasOwnProperty.call(aliases,ownerCode)){
  const owner=aliases[ownerCode];return {...identity,name:owner.name,iata:owner.iata,icao:owner.icao,operator:null,secondary:'Aircraft registry / '+cs,source:'aircraft registry'};
 }
 if(ownerCode&&ownerCode!==prefix&&/^[A-Z]{3}$/.test(ownerCode)&&ownerName){
  return {...identity,name:ownerName,iata:null,icao:ownerCode,operator:null,secondary:'Aircraft registry / '+cs,source:'aircraft registry'};
 }
 return identity;
}
function safePhotoUrl(raw,kind){try{const u=new URL(raw);if(u.protocol!=='https:'||u.username||u.password||u.port)return false;return kind==='image'?(u.hostname==='plnspttrs.net'||u.hostname.endsWith('.plnspttrs.net')):((u.hostname==='www.planespotters.net'||u.hostname==='planespotters.net')&&u.pathname.startsWith('/photo/'));}catch{return false;}}
function selectPhoto(data){if(!Array.isArray(data?.photos))return null;for(const p of data.photos){const urls=[p?.thumbnail_large?.src,p?.thumbnail?.src].filter(u=>safePhotoUrl(u,'image'));const src=urls[0];if(src&&safePhotoUrl(p?.link,'page')&&typeof p.photographer==='string'&&p.photographer.trim())return {src,alternateSrc:urls.find(u=>u!==src)||null,link:p.link,photographer:p.photographer.trim().slice(0,160)};}return null;}
const photoCache=new Map();
async function aircraftPhoto(a){
 const reg=String(a.r||'').trim().toUpperCase(),hex=String(a.hex||'').trim().toUpperCase();
 const keys=[];if(/^[A-Z0-9][A-Z0-9-]{1,14}$/.test(reg))keys.push('reg/'+encodeURIComponent(reg));if(/^[A-F0-9]{6}$/.test(hex))keys.push('hex/'+hex);
 if(!keys.length)return {photo:null,status:'no registration or hex'};
 const cacheKey=keys.join('|'),hit=photoCache.get(cacheKey);
 if(hit&&Date.now()-hit.at<(hit.photo?3600000:30000))return {photo:hit.photo,status:hit.status+' (cached)'};
 let status='no matching photo';const deadline=Date.now()+5000;
 for(const path of keys){const remaining=deadline-Date.now();if(remaining<200){status='photo lookup timeout';break;}
  try{const res=await fetch('https://api.planespotters.net/pub/photos/'+path,{headers:{Accept:'application/json','User-Agent':'SkyDesk/0.12 (private flight display; https://github.com/nikgroll/SkyDesk)'},signal:AbortSignal.timeout(Math.min(2500,remaining)),redirect:'error'});
   if(!res.ok){status='Planespotters HTTP '+res.status;if(res.status===429||res.status===403)break;continue;}
   const photo=selectPhoto(await res.json());if(photo){const entry={photo,status:'photo by '+path.split('/')[0],at:Date.now()};photoCache.set(cacheKey,entry);if(photoCache.size>100)photoCache.delete(photoCache.keys().next().value);return entry;}
  }catch{status='photo network error or timeout';}
 }
 const entry={photo:null,status,at:Date.now()};photoCache.set(cacheKey,entry);if(photoCache.size>100)photoCache.delete(photoCache.keys().next().value);return entry;
}
async function get(url){return fetch(url,{headers:{Accept:'application/json'},signal:AbortSignal.timeout(7000),redirect:'error'});}
function validTarget(type,value){return typeof value==='string'&&(type==='hex'?/^[A-F0-9]{6}$/.test(value):type==='callsign'?/^[A-Z0-9]{1,12}$/.test(value):type==='registration'?/^[A-Z0-9][A-Z0-9-]{1,14}$/.test(value):false);}
const normalized=v=>String(v||'').trim().toUpperCase().replace(/\s/g,'');
async function targetedPositions(source,target){
 const endpoint=target.type==='registration'?(source==='adsb.fi'?'registration':'reg'):target.type;
 const base=source==='adsb.fi'?'https://opendata.adsb.fi/api/v2':'https://api.adsb.lol/v2';
 try{
  const up=await fetch(base+'/'+endpoint+'/'+encodeURIComponent(target.value),{headers:{Accept:'application/json'},signal:AbortSignal.timeout(4500),redirect:'error'});
  if(!up.ok)return {source,error:'HTTP '+up.status,status:up.status};
  const data=await up.json();if(!Array.isArray(data.ac))return {source,error:'Unbekanntes Datenformat'};
  const matched=data.ac.filter(a=>normalized(a[target.type==='registration'?'r':target.type==='hex'?'hex':'flight'])===target.value&&(!target.lockHex||normalized(a.hex)===target.lockHex));
  const located=matched.filter(a=>num(a.lat)&&num(a.lon)&&Math.abs(a.lat)<=90&&Math.abs(a.lon)<=180);
  const recent=located.filter(a=>num(a.seen_pos)&&a.seen_pos>=0&&a.seen_pos<=60&&(!num(a.seen)||a.seen>=0&&a.seen<=60));
  const ambiguous=new Set(recent.map(a=>normalized(a.hex))).size>1;
  return {source,a:ambiguous?null:recent.sort((a,b)=>a.seen_pos-b.seen_pos)[0]||null,diagnostics:{source,received:data.ac.length,located:located.length,recentAirborne:recent.filter(a=>a.alt_baro!=='ground').length,tracking:true,ambiguous,matched:matched.length}};
 }catch{return {source,error:'Netzwerkfehler oder Timeout'};}
}
async function positions(source,lat,lon){
 const suffix='/lat/'+lat.toFixed(5)+'/lon/'+lon.toFixed(5)+'/dist/54';
 const url=(source==='adsb.fi'?'https://opendata.adsb.fi/api/v3':'https://api.adsb.lol/v2')+suffix;
 try{const up=await fetch(url,{headers:{Accept:'application/json'},signal:AbortSignal.timeout(4500),redirect:'error'});if(!up.ok)return {source,error:'HTTP '+up.status,status:up.status};
 const data=await up.json();if(!Array.isArray(data.ac))return {source,error:'Unbekanntes Datenformat'};
 const located=data.ac.filter(a=>num(a.lat)&&num(a.lon)&&Math.abs(a.lat)<=90&&Math.abs(a.lon)<=180);
 const recentAirborne=located.filter(a=>a.alt_baro!=='ground'&&num(a.seen_pos)&&a.seen_pos>=0&&a.seen_pos<=60&&(!num(a.seen)||a.seen>=0&&a.seen<=60)).map(a=>({...a,distance:distance(lat,lon,a)}));
 const candidates=recentAirborne.filter(a=>a.distance<=100).sort((a,b)=>a.distance-b.distance);
 return {source,a:candidates[0]||null,diagnostics:{source,received:data.ac.length,located:located.length,recentAirborne:recentAirborne.length,withinRadius:candidates.length,within50:candidates.filter(a=>a.distance<=50).length,radiusKm:100}};
 }catch{return {source,error:'Netzwerkfehler oder Timeout'};}
}
export default async function handler(req,res){
 if(req.method!=='POST'){res.setHeader('Allow','POST');return reply(res,405,{error:'POST required'});}
 const origin=req.headers.origin;
 if(origin){let host;try{host=new URL(origin).host;}catch{return reply(res,403,{error:'Ungültiger Ursprung.'});}if(host!==req.headers.host)return reply(res,403,{error:'Nur SkyDesk-Vorschau erlaubt.'});}
 let body=req.body;if(typeof body==='string'){try{body=JSON.parse(body);}catch{return reply(res,400,{error:'Ungültige Anfrage.'});}}
 const {lat,lon}=body||{};
 const tracking=body?.kind==='track';
 const target=tracking?{type:body.type,value:normalized(body.value),lockHex:normalized(body.lockHex)}:null;
 if(tracking?(!validTarget(target.type,target.value)||(target.lockHex&&!validTarget('hex',target.lockHex))):(body?.kind!=='nearby'||!num(lat)||!num(lon)||Math.abs(lat)>90||Math.abs(lon)>180))return reply(res,400,{error:'Ungültige Suchanfrage.'});
 const queryKey=tracking?'track:'+target.type+':'+target.value:'nearby';
 const now=Date.now();if(now-windowStart>=86400000){windowStart=now;calls=0;}
 const ip=String(req.headers['x-vercel-forwarded-for']||req.headers['x-forwarded-for']||'unknown').split(',')[0].trim();
 for(const [key,bucket] of ipLimits)if(now-bucket.at>=60000)ipLimits.delete(key);
 for(const [key,v] of recent)if(now-v.at>=25000)recent.delete(key);
 const cacheKey=ip+'|'+queryKey;const previous=recent.get(cacheKey);
 const compatible=previous&&(!tracking||!target.lockHex||(previous.data.ac.length===1&&normalized(previous.data.ac[0].hex)===target.lockHex));
 if(compatible&&(tracking||distance(lat,lon,{lat:previous.lat,lon:previous.lon})<=2)&&now-previous.at<25000){
   return reply(res,200,{...previous.data,cached:true,observedAt:previous.at});
 }
 function remember(data){const at=Date.now();recent.set(cacheKey,{lat,lon,queryKey,at,data});if(recent.size>1000)recent.delete(recent.keys().next().value);return reply(res,200,{...data,cached:false,observedAt:at});}
 for(const [key,t] of fallbackLimits)if(now-t>=180000)fallbackLimits.delete(key);
 // Allow short bursts when changing modes, while retaining a per-IP average limit and provider pacing.
 const bucket=ipLimits.get(ip)||{tokens:2,at:now};
 const tokens=Math.min(2,bucket.tokens+Math.max(0,now-bucket.at)/15000);
 const globalWait=Math.max(0,1100-(now-lastPrimary));
 const userWait=tokens<1?(1-tokens)*15000:0;
 if(globalWait||userWait||(!ipLimits.has(ip)&&ipLimits.size>=1000)){
  const wait=Math.max(globalWait,userWait,(!ipLimits.has(ip)&&ipLimits.size>=1000)?15000:0);
  res.setHeader('Retry-After',String(Math.max(1,Math.ceil(wait/1000))));return reply(res,429,{error:'Kurze Abfragepause.'});
 }
 ipLimits.set(ip,{tokens:tokens-1,at:now});lastPrimary=now;
 try{
  const lookup=source=>tracking?targetedPositions(source,target):positions(source,lat,lon);
  const primary=await lookup('adsb.fi');let chosen=primary;let fallbackState='not needed';
  if(primary.error||(!primary.a&&!primary.diagnostics?.ambiguous)){
   if(calls<480&&!fallbackLimits.has(ip)&&fallbackLimits.size<1000&&Date.now()-lastFallback>=180000){
    fallbackLimits.set(ip,Date.now());lastFallback=Date.now();calls++;
    const backup=await lookup('ADSB.lol');fallbackState=backup.error?backup.error:'checked';
    if(!backup.error&&(backup.a||backup.diagnostics?.ambiguous||primary.error))chosen=backup;
   }else{fallbackState='cooldown or quota';}
  }
  if(chosen.error){res.setHeader('Retry-After','30');return reply(res,chosen.status===429?429:502,{error:'Positionsdaten nicht verfügbar: '+primary.source+' '+primary.error+'; ADSB.lol '+fallbackState});}
  const a=chosen.a;
  const diagnostics={...chosen.diagnostics,primary:primary.error||'OK',fallback:fallbackState};
  if(!a)return remember({ac:[],route:null,diagnostics});
  const photoPromise=aircraftPhoto(a);const airframePromise=aircraftIdentity(a);
  const cs=String(a.flight||'').trim().toUpperCase().replace(/\s/g,'');let route=null;const validCs=/^[A-Z0-9]{1,12}$/.test(cs);const routeSetPromise=validCs?routeSet(a,cs):Promise.resolve({route:null,status:'no callsign',source:'ADSB.im'});
  if(validCs){
   const cached=routeCache.get(cs);
   if(cached&&now-cached.at<(cached.route?180000:30000))route=cached.route;
   else{try{const rr=await get('https://api.adsbdb.com/v0/callsign/'+encodeURIComponent(cs));if(rr.ok){route=(await rr.json()).response?.flightroute||null;}if(rr.ok||rr.status===404){routeCache.set(cs,{route,at:now});if(routeCache.size>100)routeCache.delete(routeCache.keys().next().value);}}catch{/* Position remains usable without route. */}}
  }
  const fields=['hex','flight','lat','lon','alt_baro','gs','track','true_heading','mag_heading','seen_pos','seen','t','r'];
  const media=await photoPromise;
  const identity=resolveIdentity(a,route,await airframePromise);const alternative=await routeSetPromise;let selectedRoute=checkedRoute(a,alternative.route,'ADSB.im')||checkedRoute(a,route,'ADSBDB');let routeBackup={status:'not needed'},standing={status:'not needed'};if(!selectedRoute&&validCs){
 [routeBackup,standing]=await Promise.all([routeSet(a,cs,'ADSB.lol routes'),standingRoute(a,cs)]);
 selectedRoute=checkedRoute(a,routeBackup.route,'ADSB.lol routes')||checkedRoute(a,standing.route,'VRS standing data');
 }
  return remember({ac:[Object.fromEntries(fields.filter(k=>a[k]!==undefined).map(k=>[k,a[k]]))],route:selectedRoute,identity,photo:media.photo,diagnostics:{...diagnostics,photo:media.status,identity:identity.source,route:selectedRoute?.source||'rejected or unavailable',routePrimary:alternative.status,routeBackup:routeBackup.status,routeStanding:standing.status,routeDatabase:route?(plausible(a,route)?'OK':'rejected by position/track'):'unavailable'}});
 }catch{return reply(res,502,{error:'Datenanbieter derzeit nicht erreichbar.'});}
}
