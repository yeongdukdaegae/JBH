// UPnP 시험용 가짜 공유기 (InternetGatewayDevice) — Locmitt · PortBreaker (jdh port · 서버 "upnp": true)
//   설명 XML · AddPortMapping · DeletePortMapping · GetExternalIPAddress · GetSpecificPortMappingEntry · GetGenericPortMappingEntry
//   node tests/upnp_fake.js [포트=7097] [바깥 주소=198.51.100.7] → JDH_UPNP=http://127.0.0.1:7097/desc.xml
//   열린 포워딩은 메모리에 (끝날 때까지) · 각 요청을 한 줄로 찍음 (soap 동작 …)
'use strict';
const http = require('http');
const port = +(process.argv[2] || 7097), ext = process.argv[3] || '198.51.100.7';
const maps = new Map();   // "TCP 7000" → {client, in, desc, lease, enabled}
maps.set('UDP 3074', { client: '192.168.0.77', in: 3074, desc: 'Console', lease: 0, enabled: 1 });   // 다른 기기가 연 것 (목록 시험)
const desc = `<?xml version="1.0"?><root xmlns="urn:schemas-upnp-org:device-1-0"><device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType><deviceList><device><deviceList><device>
<serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId><controlURL>/ctl/IPConn</controlURL></service></serviceList>
</device></deviceList></device></deviceList></device></root>`;
const env = (act, body) => `<?xml version="1.0"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Body><u:${act}Response xmlns:u="urn:schemas-upnp-org:service:WANIPConnection:1">${body}</u:${act}Response></s:Body></s:Envelope>`;
const fault = code => `<?xml version="1.0"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Body><s:Fault><faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail><UPnPError xmlns="urn:schemas-upnp-org:control-1-0"><errorCode>${code}</errorCode><errorDescription>x</errorDescription></UPnPError></detail></s:Fault></s:Body></s:Envelope>`;
const entry = (k, m) => { const [pr, ep] = k.split(' '); return `<NewRemoteHost></NewRemoteHost><NewExternalPort>${ep}</NewExternalPort><NewProtocol>${pr}</NewProtocol><NewInternalPort>${m.in}</NewInternalPort><NewInternalClient>${m.client}</NewInternalClient><NewEnabled>${m.enabled}</NewEnabled><NewPortMappingDescription>${m.desc}</NewPortMappingDescription><NewLeaseDuration>${m.lease}</NewLeaseDuration>`; };
http.createServer((q, s) => {
  let b = ''; q.on('data', d => b += d); q.on('end', () => {
    if (q.method === 'GET' && q.url === '/desc.xml') { s.writeHead(200, { 'Content-Type': 'text/xml' }); return s.end(desc); }
    const act = String(q.headers.soapaction || '').replace(/"/g, '').split('#')[1];
    const f = n => (b.match(new RegExp(`<${n}>([^<]*)</${n}>`)) || [])[1];
    const key = `${f('NewProtocol')} ${f('NewExternalPort')}`;
    let out = '', err = 0;
    if (act === 'AddPortMapping') {
      const old = maps.get(key);
      if (old && old.client !== f('NewInternalClient')) err = 718;
      else maps.set(key, { client: f('NewInternalClient'), in: +f('NewInternalPort'), desc: f('NewPortMappingDescription'), lease: +f('NewLeaseDuration'), enabled: 1 });
      console.log('soap', act, `${key.replace(' ', ' ')} -> ${f('NewInternalClient')}:${f('NewInternalPort')} lease=${f('NewLeaseDuration')} desc=${f('NewPortMappingDescription')}${err ? ' err=' + err : ''}`);
    } else if (act === 'DeletePortMapping') { if (!maps.delete(key)) err = 714; console.log('soap', act, f('NewExternalPort'), f('NewProtocol') || ''); }
    else if (act === 'GetSpecificPortMappingEntry') { const m = maps.get(key); if (m) out = entry(key, m).replace(/<NewRemoteHost><\/NewRemoteHost><NewExternalPort>[^<]*<\/NewExternalPort><NewProtocol>[^<]*<\/NewProtocol>/, ''); else err = 714; console.log('soap', act, key); }
    else if (act === 'GetGenericPortMappingEntry') { const i = +f('NewPortMappingIndex'), k = [...maps.keys()][i]; if (k) out = entry(k, maps.get(k)); else err = 713; console.log('soap', act, i); }
    else if (act === 'GetExternalIPAddress') { out = `<NewExternalIPAddress>${ext}</NewExternalIPAddress>`; console.log('soap', act); }
    else { err = 401; console.log('soap', act); }
    if (err) { s.writeHead(500, { 'Content-Type': 'text/xml' }); return s.end(fault(err)); }
    s.writeHead(200, { 'Content-Type': 'text/xml' }); s.end(env(act, out));
  });
}).listen(port, () => console.log('fake igd http://127.0.0.1:' + port + '/desc.xml · external ' + ext));
