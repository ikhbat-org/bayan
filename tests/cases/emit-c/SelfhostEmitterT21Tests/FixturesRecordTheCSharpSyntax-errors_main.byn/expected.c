assert 158..176
165..176 binaryExpr 165..176 left(memberExpr 165..171 member(167..171))
assert 177..197
184..197 nameExpr 184..197
assert 198..217
205..217 binaryExpr 205..217 left(binaryExpr 205..212 left(literalExpr 205..206))
assert 218..237
225..237 binaryExpr 225..237 left(callExpr 225..232 callee(nameExpr 225..227))
assert 238..272
245..272 binaryExpr 245..272 left(binaryExpr 245..268 left(literalExpr 245..264))
assert 273..289
280..289 binaryExpr 280..289 left(memberExpr 280..283 member(282..283))
assert 290..308
297..308 binaryExpr 297..308 left(indexExpr 297..303 target(nameExpr 297..298))
297..303 indexExpr 297..303 target(nameExpr 297..298)
297..298 nameExpr 297..298
299..302 literalExpr 299..302
307..308 literalExpr 307..308
assert 309..340
316..340 binaryExpr 316..340 left(binaryExpr 316..335 left(memberExpr 316..329 member(323..329)))
316..335 binaryExpr 316..335 left(memberExpr 316..329 member(323..329))
316..329 memberExpr 316..329 member(323..329)
316..322 collectionExpr 316..322
317..318 literalExpr 317..318
320..321 literalExpr 320..321
332..335 memberExpr 332..335 member(334..335)
332..333 nameExpr 332..333
339..340 literalExpr 339..340
assert 341..376
348..376 binaryExpr 348..376 left(binaryExpr 348..358 left(unaryExpr 348..353 operand(negate parenExpr 349..353 inner(unaryExpr 350..352 operand(negate literalExpr 351..352)))))
348..358 binaryExpr 348..358 left(unaryExpr 348..353 operand(negate parenExpr 349..353 inner(unaryExpr 350..352 operand(negate literalExpr 351..352))))
348..353 unaryExpr 348..353 operand(negate parenExpr 349..353 inner(unaryExpr 350..352 operand(negate literalExpr 351..352)))
350..352 unaryExpr 350..352 operand(negate literalExpr 351..352)
357..358 literalExpr 357..358
362..376 binaryExpr 362..376 left(unaryExpr 362..367 operand(notKeyword literalExpr 363..367))
362..367 unaryExpr 362..367 operand(notKeyword literalExpr 363..367)
363..367 literalExpr 363..367
371..376 literalExpr 371..376