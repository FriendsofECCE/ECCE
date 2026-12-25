---
type: pitfall
title: "Each property request costs a disk sync on the data server: write all of a resource's properties at once"
area: services
paths: ["src/dsm/xml/VDoc.C", "src/dsm/edsiimpl/EDSIFactory.C", "src/dsm/edsiimpl/StoredCalcCopy.C", "tests/apps/examples_server_test.py"]
issues: [569]
---
mod_dav_fs keeps the properties of each file in a Berkeley DB file (Debian),
which is synced to disk when it is closed. A PROPPATCH took 0.6 s on a busy
hard disk, a PUT, MKCOL or MOVE 1 to 2 ms: 97 % of the time of copying the
examples to a server. A new calculation wrote its document and collection
names one request at a time (19 on its folder); `VDoc::createProperties`
now sends them together.

- One `putMetaData` with everything known, never one per property.
- WebDAV has no request for the properties of several files, so a copied
  calculation still needs one per result file (about 35).
- Do not change the DBM type to avoid the sync: properties already stored
  would no longer be read.
- `apps_examples_server` counts the requests on a calculation's folder.
- `describeMetaData` gives names and no values on a data server (`propname`),
  names and values in a local folder.  For values call `getMetaData` with no
  names asked: that is what tells an untouched example from the user's own.
