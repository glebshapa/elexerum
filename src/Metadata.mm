#import <Foundation/Foundation.h>
#include <cstdint>
#include <span>
#include <string>

namespace elexerum {

std::string presetAuthor(std::span<const std::uint8_t> json)
{
    @autoreleasepool {
        NSData* data = [NSData dataWithBytes:json.data() length:json.size()];
        id object = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if (![object isKindOfClass:[NSDictionary class]]) return {};
        id value = [(NSDictionary*)object objectForKey:@"presetAuthor"];
        if (![value isKindOfClass:[NSString class]]) return {};
        NSString* author = value;
        if (author.length > 256) author = [author substringToIndex:256];
        const char* utf8 = author.UTF8String;
        return utf8 ? std::string(utf8) : std::string{};
    }
}

} // namespace elexerum
