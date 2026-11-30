// pdfpages in.pdf outprefix [width]: each page of a PDF to outprefix-N.png (PDFKit, arm64)
#import <Cocoa/Cocoa.h>
#import <PDFKit/PDFKit.h>
int main(int c, const char **v) { @autoreleasepool {
  PDFDocument *d = [[PDFDocument alloc] initWithURL:[NSURL fileURLWithPath:@(v[1])]];
  double W = c > 3 ? atof(v[3]) : 1600;
  for (NSInteger i = 0; i < d.pageCount; i++) {
    PDFPage *p = [d pageAtIndex:i]; NSRect b = [p boundsForBox:kPDFDisplayBoxMediaBox];
    NSSize sz = NSMakeSize(W, W * b.size.height / b.size.width);
    NSImage *im = [p thumbnailOfSize:sz forBox:kPDFDisplayBoxMediaBox];
    NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithData:[im TIFFRepresentation]];
    NSString *o = [NSString stringWithFormat:@"%s-%ld.png", v[2], (long)i + 1];
    [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:o atomically:YES];
    printf("%s\n", o.UTF8String);
  } } return 0; }
