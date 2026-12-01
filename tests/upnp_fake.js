// Locmitt UPnP 시험용 가짜 공유기 (InternetGatewayDevice) — 설명 XML · AddPortMapping · GetExternalIPAddress · DeletePortMapping
//   node tests/upnp_fake.js [포트=7097] [바깥 주소=198.51.100.7] → JDH_LOCMITT_UPNP=http://127.0.0.1:7097/desc.xml
'use strict';
const http = require('http');
const port = +(process.argv[2] || 7097), ext = process.argv[3] || '198.51.100.7';
const desc = `<?xml version="1.0"?><root xmlns="urn:schemas-upnp-org:device-1-0"><device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType><deviceList><device><deviceList><device>
<serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId><controlURL>/ctl/IPConn</controlURL></service></serviceList>
</device></deviceList></device></deviceList></device></root>`;
http.createServer((q, s) => {
  let b = ''; q.on('data', d => b += d); q.on('end', () => {
    if (q.method === 'GET' && q.url === '/desc.xml') { s.writeHead(200, { 'Content-Type': 'text/xml' }); return s.end(desc); }
    const act = String(q.headers.soapaction || '').replace(/"/g, '').split('#')[1];
    const f = n => (b.match(new RegExp(`<${n}>([^<]*)</${n}>`)) || [])[1];
    console.log('soap', act, act === 'AddPortMapping' ? `${f('NewProtocol')} ${f('NewExternalPort')} -> ${f('NewInternalClient')}:${f('NewInternalPort')} lease=${f('NewLeaseDuration')}` : act === 'DeletePortMapping' ? f('NewExternalPort') : '');
    const body = act === 'GetExternalIPAddress' ? `<NewExternalIPAddress>${ext}</NewExternalIPAddress>` : '';
    s.writeHead(200, { 'Content-Type': 'text/xml' });
    s.end(`<?xml version="1.0"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Body><u:${act}Response xmlns:u="urn:schemas-upnp-org:service:WANIPConnection:1">${body}</u:${act}Response></s:Body></s:Envelope>`);
  });
}).listen(port, () => console.log('fake igd http://127.0.0.1:' + port + '/desc.xml · external ' + ext));
