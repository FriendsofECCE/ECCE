---
type: pitfall
title: "A live Xerces node list walks the whole document again after each change"
area: services
paths: [src/dsm/xml/ResourceDescriptor.C, include/dsm/ResourceDescriptor.H, tests/packs/pack_merge.C, tests/packs/pack_merge_test.py]
issues: [628, 475]
---
`doc->getElementsByTagName()` is a live list: after any change of the document
its next `getLength()` or `item()` starts at the first node again, and
`getLength()` always walks to the end. `ResourceDescriptor::mergeCodeFragments`
asked for such a list for every block and parent of every pack: about 4000
walks, 2 to 4 s of the start of every program. It now keeps the first type of
each name in a map beside the document.

- The map must behave as the search did: the first type of a name wins, and
  the types inside an added block count too.
- `packs_merge` compares the document byte for byte with the plain search (kept
  in the test) and counts the walks by standing in for one function of Xerces
  (Linux only). It counts walks and no seconds, so a busy machine cannot fail it.
- A saved merged document is not worth its rules: about 0.4 s are left, most of
  it for reading the XML files.
