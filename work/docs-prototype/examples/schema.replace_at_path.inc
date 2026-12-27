const sensor boiler{7, "boiler", {"cellar", "house 3"}};
std::vector<std::byte> message;
cbor::schema::encode(message, boiler);

const std::uint32_t id{8};
cbor::schema::replace_at_path<"$.id", sensor>(message, id);

sensor read;
cbor::schema::decode(message, read);
read.id
