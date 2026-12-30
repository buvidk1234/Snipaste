#include "core/recognition/barcode_service.h"

#include <QStringList>
#import <Vision/Vision.h>

namespace snipin::core {

BarcodeResult BarcodeService::recognize(const QImage &image)
{
    @autoreleasepool {
        CGImageRef pixels = image.convertToFormat(QImage::Format_ARGB32_Premultiplied).toCGImage();
        if (!pixels)
            return {false, {}, QStringLiteral("没有可识别的图像")};
        auto *handler = [[VNImageRequestHandler alloc] initWithCGImage:pixels options:@{}];
        CGImageRelease(pixels);
        auto *request = [VNDetectBarcodesRequest new];
        NSError *error = nil;
        if (![handler performRequests:@[request] error:&error])
            return {false, {}, QString::fromNSString(error.localizedDescription)};

        QStringList codes;
        for (VNBarcodeObservation *code in request.results) {
            if (code.payloadStringValue.length)
                codes.append(QString::fromNSString(code.payloadStringValue));
        }
        if (codes.isEmpty())
            return {false, {}, QStringLiteral("没有识别到二维码或条码")};
        return {true, codes.join(QChar('\n')), {}};
    }
}

} // namespace snipin::core
