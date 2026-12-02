import { timingSafeEqual } from 'node:crypto';

// Same-origin, read-only test gateway for two fixed providers. Never accept arbitrary URLs.
function reply(res,status,data){
 res.setHeader('Cache-Control','private, no-store');
 return res.status(status).json(data);
}
export default async function handler(req,res){
 if(req.method!=='POST'){res.setHeader('Allow','POST');return reply(res,405,{error:'POST required'});}
 const token=process.env.SKYDESK_PREVIEW_TOKEN;
 if(!token||token.length<16)return reply(res,503,{error:'Vorschau-Code am Server noch nicht eingerichtet.'});
 const actual=Buffer.from(String(req.headers.authorization||''));const expected=Buffer.from('Bearer '+token);
 if(actual.length!==expected.length||!timingSafeEqual(actual,expected))return reply(res,401,{error:'Vorschau-Code falsch oder fehlt.'});
 let body=req.body;
 if(typeof body==='string'){try{body=JSON.parse(body);}catch{return reply(res,400,{error:'Ungültige Anfrage.'});}}
 if(!body||typeof body!=='object')return reply(res,400,{error:'Ungültige Anfrage.'});
 let url;const headers={'Accept':'application/json'};
 if(body.kind==='nearby'){
   const {lat,lon}=body;
   if(typeof lat!=='number'||typeof lon!=='number'||!Number.isFinite(lat)||!Number.isFinite(lon)||Math.abs(lat)>90||Math.abs(lon)>180)return reply(res,400,{error:'Ungültige Koordinaten.'});
   url='https://api.adsb.lol/v2/point/'+lat.toFixed(5)+'/'+lon.toFixed(5)+'/6';
   if(process.env.ADSB_LOL_API_KEY)headers['x-api-key']=process.env.ADSB_LOL_API_KEY;
 }else if(body.kind==='route'){
   const cs=body.callsign;
   if(typeof cs!=='string'||!/^[A-Z0-9]{1,12}$/.test(cs))return reply(res,400,{error:'Ungültiger Callsign.'});
   url='https://api.adsbdb.com/v0/callsign/'+encodeURIComponent(cs);
 }else{return reply(res,400,{error:'Unbekannte Anfrage.'});}
 try{
   const up=await fetch(url,{headers,signal:AbortSignal.timeout(10000),redirect:'error'});
   if(!up.ok){const retry=up.headers.get('retry-after');if(retry)res.setHeader('Retry-After',retry);return reply(res,up.status===429?429:up.status===404?404:502,{error:up.status===429?'Anbieter-Kontingent erreicht.':('Datenanbieter HTTP '+up.status)});}
   return reply(res,200,await up.json());
 }catch{return reply(res,502,{error:'Datenanbieter derzeit nicht erreichbar.'});}
}
