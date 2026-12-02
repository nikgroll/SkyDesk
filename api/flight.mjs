// Password-free read-only preview. Fixed upstreams, no paid credentials.
// Limits below are per warm function instance, not distributed hard quotas.
const ipLimits=new Map(),routeCache=new Map(),recent=new Map();
const fallbackLimits=new Map();let windowStart=Date.now(),calls=0,lastPrimary=0,lastFallback=0;
function reply(res,status,data){res.setHeader('Cache-Control','private, no-store');return res.status(status).json(data);}
function distance(lat,lon,a){const r=Math.PI/180,h=Math.sin((a.lat-lat)*r/2)**2+Math.cos(lat*r)*Math.cos(a.lat*r)*Math.sin((a.lon-lon)*r/2)**2;return 12742*Math.asin(Math.sqrt(Math.max(0,Math.min(1,h))));}
const num=n=>typeof n==='number'&&Number.isFinite(n);
function airportPoint(a){const lat=a?.latitude,lon=a?.longitude;return num(lat)&&num(lon)&&Math.abs(lat)<=90&&Math.abs(lon)<=180?{lat,lon}:null;}
function plausible(a,r){const o=airportPoint(r?.origin),d=airportPoint(r?.destination);if(!o||!d)return false;const leg=distance(o.lat,o.lon,d),left=distance(a.lat,a.lon,o),right=distance(a.lat,a.lon,d);return leg>0&&left+right<=Math.max(leg*1.35,leg+150);}
function checkedRoute(a,r){if(!r)return null;if(plausible(a,r))return {...r,plausible:true};return {airline:r.airline,callsign_iata:r.callsign_iata,plausible:false};}
function safePhotoUrl(raw,kind){try{const u=new URL(raw);if(u.protocol!=='https:'||u.username||u.password||u.port)return false;return kind==='image'?(u.hostname==='plnspttrs.net'||u.hostname.endsWith('.plnspttrs.net')):((u.hostname==='www.planespotters.net'||u.hostname==='planespotters.net')&&u.pathname.startsWith('/photo/'));}catch{return false;}}
function selectPhoto(data){if(!Array.isArray(data?.photos))return null;for(const p of data.photos){const src=p?.thumbnail?.src||p?.thumbnail_large?.src;if(safePhotoUrl(src,'image')&&safePhotoUrl(p?.link,'page')&&typeof p.photographer==='string'&&p.photographer.trim())return {src,link:p.link,photographer:p.photographer.trim().slice(0,160)};}return null;}
async function aircraftPhoto(a){const reg=String(a.r||'').trim().toUpperCase(),hex=String(a.hex||'').trim().toUpperCase();const path=/^[A-Z0-9][A-Z0-9-]{1,14}$/.test(reg)?'reg/'+encodeURIComponent(reg):/^[A-F0-9]{6}$/.test(hex)?'hex/'+hex:null;if(!path)return null;try{const res=await fetch('https://api.planespotters.net/pub/photos/'+path,{headers:{Accept:'application/json'},signal:AbortSignal.timeout(3500),redirect:'error'});return res.ok?selectPhoto(await res.json()):null;}catch{return null;}}
async function get(url){return fetch(url,{headers:{Accept:'application/json'},signal:AbortSignal.timeout(7000),redirect:'error'});}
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
 if(body?.kind!=='nearby'||!num(lat)||!num(lon)||Math.abs(lat)>90||Math.abs(lon)>180)return reply(res,400,{error:'Ungültige Koordinaten.'});
 const now=Date.now();if(now-windowStart>=86400000){windowStart=now;calls=0;}
 const ip=String(req.headers['x-vercel-forwarded-for']||req.headers['x-forwarded-for']||'unknown').split(',')[0].trim();
 for(const [key,t] of ipLimits)if(now-t>=15000)ipLimits.delete(key);
 for(const [key,v] of recent)if(now-v.at>=25000)recent.delete(key);
 const previous=recent.get(ip);
 if(previous&&distance(lat,lon,{lat:previous.lat,lon:previous.lon})<=2&&now-previous.at<25000){
   return reply(res,200,{...previous.data,cached:true,observedAt:previous.at});
 }
 function remember(data){const at=Date.now();recent.set(ip,{lat,lon,at,data});if(recent.size>1000)recent.delete(recent.keys().next().value);return reply(res,200,{...data,cached:false,observedAt:at});}
 for(const [key,t] of fallbackLimits)if(now-t>=180000)fallbackLimits.delete(key);
 if(ipLimits.has(ip)||ipLimits.size>=1000||now-lastPrimary<1100){res.setHeader('Retry-After','30');return reply(res,429,{error:'Kurze Abfragepause.'});}
 ipLimits.set(ip,now);lastPrimary=now;
 try{
  const primary=await positions('adsb.fi',lat,lon);let chosen=primary;let fallbackState='not needed';
  if(primary.error||!primary.a){
   if(calls<480&&!fallbackLimits.has(ip)&&fallbackLimits.size<1000&&Date.now()-lastFallback>=180000){
    fallbackLimits.set(ip,Date.now());lastFallback=Date.now();calls++;
    const backup=await positions('ADSB.lol',lat,lon);fallbackState=backup.error?backup.error:'checked';
    if(!backup.error&&(backup.a||primary.error))chosen=backup;
   }else{fallbackState='cooldown or quota';}
  }
  if(chosen.error){res.setHeader('Retry-After','30');return reply(res,chosen.status===429?429:502,{error:'Positionsdaten nicht verfügbar: '+primary.source+' '+primary.error+'; ADSB.lol '+fallbackState});}
  const a=chosen.a;
  const diagnostics={...chosen.diagnostics,primary:primary.error||'OK',fallback:fallbackState};
  if(!a)return remember({ac:[],route:null,diagnostics});
  const photoPromise=aircraftPhoto(a);
  const cs=String(a.flight||'').trim().toUpperCase().replace(/\s/g,'');let route=null;
  if(/^[A-Z0-9]{1,12}$/.test(cs)){
   const cached=routeCache.get(cs);
   if(cached&&now-cached.at<(cached.route?900000:300000))route=cached.route;
   else{try{const rr=await get('https://api.adsbdb.com/v0/callsign/'+encodeURIComponent(cs));if(rr.ok){route=(await rr.json()).response?.flightroute||null;}if(rr.ok||rr.status===404){routeCache.set(cs,{route,at:now});if(routeCache.size>100)routeCache.delete(routeCache.keys().next().value);}}catch{/* Position remains usable without route. */}}
  }
  const fields=['hex','flight','lat','lon','alt_baro','gs','track','seen_pos','seen','t','r'];
  return remember({ac:[Object.fromEntries(fields.filter(k=>a[k]!==undefined).map(k=>[k,a[k]]))],route:checkedRoute(a,route),photo:await photoPromise,diagnostics});
 }catch{return reply(res,502,{error:'Datenanbieter derzeit nicht erreichbar.'});}
}
