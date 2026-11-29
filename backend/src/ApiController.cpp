#include "ApiController.h"
#include <openssl/sha.h>
#include <openssl/rand.h>
#include <argon2.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <json/json.h>
#include <array>
#include <cstdio>
#include <thread>
#include <atomic>
#include <unistd.h>
#include <cstdint>

namespace {
std::string shellQuote(const std::string& value) {
  std::string out = "'";
  for (char c : value) out += c == '\'' ? "'\\''" : std::string(1,c);
  out += "'";
  return out;
}

std::string escapeSql(const std::string& value) {
  std::string out;
  out.reserve(value.size());
  for (char c : value) out += c == '\'' ? "''" : std::string(1,c);
  return out;
}

std::string nowUtc(int secondsAhead=0) {
  auto seconds=std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()+std::chrono::seconds(secondsAhead)); std::tm tm{}; gmtime_r(&seconds,&tm); char buffer[32]; std::strftime(buffer,sizeof(buffer),"%Y-%m-%dT%H:%M:%SZ",&tm); return buffer;
}

void cleanupExpired(Database& database, const std::filesystem::path& root) {
    auto rows = database.query("SELECT id,storage_key FROM files WHERE expires_at < '"+nowUtc()+"' AND deleted_at IS NULL;");
    for (const auto& row : rows) {
      if (row.size()<2) continue;
      std::error_code error;
      std::filesystem::remove(root/row[1],error);
      std::filesystem::remove(root/"thumbnails"/(row[0]+".jpg"),error);
      database.execute("UPDATE shares SET revoked_at='"+nowUtc()+"' WHERE file_id='"+escapeSql(row[0])+"' AND revoked_at IS NULL;");
      database.execute("UPDATE files SET deleted_at='"+nowUtc()+"',status='expired' WHERE id='"+escapeSql(row[0])+"';");
    }
  }

std::string uuid() {
  std::random_device rd; std::mt19937_64 rng(rd()); std::uniform_int_distribution<unsigned int> dist(0,15); const char* hex="0123456789abcdef";
  std::string id; for(int i=0;i<32;++i) id+=hex[dist(rng)]; return id;
}

std::string sha256(const std::string& value) {
  unsigned char digest[SHA256_DIGEST_LENGTH]; SHA256(reinterpret_cast<const unsigned char*>(value.data()),value.size(),digest); std::ostringstream out; out<<std::hex;
  for(unsigned char byte:digest) out<<std::setw(2)<<std::setfill('0')<<static_cast<int>(byte); return out.str();
}

Json::Value userJson(const std::string& id,const std::string& username) { Json::Value result; result["id"]=id; result["username"]=username; return result; }

std::string pathSegment(const drogon::HttpRequestPtr& request,std::size_t index) {
  std::vector<std::string> segments; std::stringstream stream(request->getPath()); std::string segment;
  while(std::getline(stream,segment,'/')) if(!segment.empty()) segments.push_back(segment);
  return index<segments.size()?segments[index]:"";
}

std::string detectMime(const std::filesystem::path& path,const std::string& name) {
  std::ifstream input(path,std::ios::binary); std::array<unsigned char,16> bytes{}; input.read(reinterpret_cast<char*>(bytes.data()),bytes.size()); auto read=static_cast<size_t>(input.gcount());
  if(read>=4) { if(bytes[0]=='%'&&bytes[1]=='P'&&bytes[2]=='D'&&bytes[3]=='F') return "application/pdf"; if(bytes[0]==0x89&&bytes[1]=='P'&&bytes[2]=='N'&&bytes[3]=='G') return "image/png"; if(bytes[0]==0xff&&bytes[1]==0xd8&&bytes[2]==0xff) return "image/jpeg"; if(bytes[0]=='G'&&bytes[1]=='I'&&bytes[2]=='F') return "image/gif"; if(read>=12&&bytes[0]=='R'&&bytes[1]=='I'&&bytes[2]=='F'&&bytes[3]=='F'&&bytes[8]=='W'&&bytes[9]=='A'&&bytes[10]=='V'&&bytes[11]=='E') return "audio/wav"; }
  if(read>=12&&bytes[4]=='f'&&bytes[5]=='t'&&bytes[6]=='y'&&bytes[7]=='p') return "video/mp4";
  auto dot=name.rfind('.'); std::string ext=dot==std::string::npos?"":name.substr(dot+1); std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(::tolower(c));});
  if(ext=="webp") return "image/webp"; if(ext=="mp4"||ext=="m4v") return "video/mp4"; if(ext=="mov") return "video/quicktime"; if(ext=="webm") return "video/webm"; if(ext=="mkv") return "video/x-matroska"; if(ext=="mp3") return "audio/mpeg"; if(ext=="m4a"||ext=="aac") return "audio/mp4"; if(ext=="ogg"||ext=="oga") return "audio/ogg"; if(ext=="flac") return "audio/flac"; if(ext=="txt") return "text/plain"; if(ext=="zip") return "application/zip"; if(ext=="json") return "application/json"; return "application/octet-stream";
}

bool isBlockedMime(const std::string& mime) { return mime.find("x-msdownload")!=std::string::npos||mime.find("x-dosexec")!=std::string::npos||mime.find("x-executable")!=std::string::npos||mime=="application/x-sh"||mime=="application/x-httpd-php"; }

Json::Value ffprobeMetadata(const std::filesystem::path& path) {
  Json::Value result; std::array<char,4096> buffer{}; std::string command="ffprobe -v error -print_format json -show_format -show_streams "+shellQuote(path.string())+" 2>/dev/null"; FILE* pipe=popen(command.c_str(),"r"); if(!pipe) return result; std::string output; while(fgets(buffer.data(),buffer.size(),pipe)) output+=buffer.data(); pclose(pipe); Json::CharReaderBuilder builder; std::istringstream input(output); std::string errors; Json::parseFromStream(builder,input,&result,&errors); return result;
}

std::string generateThumbnail(const std::filesystem::path& source,const std::string& id,const std::string& mime) {
  if(mime.rfind("image/",0)!=0&&mime.rfind("video/",0)!=0) return ""; auto root=std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT")?std::getenv("DROPX_STORAGE_ROOT"):"storage/uploads"); auto thumbnailRoot=root/"thumbnails"; std::filesystem::create_directories(thumbnailRoot); auto thumbnail=thumbnailRoot/(id+".jpg"); std::string filter=mime.rfind("image/",0)==0?"scale='min(480,iw)':-1":"thumbnail,scale='min(480,iw)':-1"; std::string command="ffmpeg -v error -y -i "+shellQuote(source.string())+" -vf "+shellQuote(filter)+" -frames:v 1 "+shellQuote(thumbnail.string())+" >/dev/null 2>&1"; if(std::system(command.c_str())!=0) return ""; return thumbnail.filename().string();
}

void serveFileRange(const drogon::HttpRequestPtr& request,std::function<void(const drogon::HttpResponsePtr&)>&& callback,const std::filesystem::path& path,const std::string& originalName,const std::string& mime) {
  auto range=request->getHeader("Range"); if(range.empty()) { callback(drogon::HttpResponse::newFileResponse(path.string(),originalName,drogon::CT_CUSTOM,mime,request)); return; }
  std::ifstream input(path,std::ios::binary); if(!input){callback(drogon::HttpResponse::newNotFoundResponse());return;} input.seekg(0,std::ios::end); auto size=static_cast<std::uint64_t>(input.tellg()); std::uint64_t start=0,end=size?size-1:0;
  if(range.rfind("bytes=",0)==0){auto spec=range.substr(6);auto dash=spec.find('-');try{if(dash!=std::string::npos&&dash>0)start=std::stoull(spec.substr(0,dash));if(dash!=std::string::npos&&dash+1<spec.size())end=std::stoull(spec.substr(dash+1));}catch(...){}}
  if(start>=size||end>=size||end<start){auto response=drogon::HttpResponse::newHttpResponse();response->setStatusCode(drogon::k416RequestedRangeNotSatisfiable);response->addHeader("Content-Range","bytes */"+std::to_string(size));callback(response);return;}
  auto length=end-start+1; input.seekg(static_cast<std::streamoff>(start)); std::string body(static_cast<size_t>(length),'\0'); input.read(body.data(),static_cast<std::streamsize>(length)); auto response=drogon::HttpResponse::newHttpResponse(); response->setStatusCode(drogon::k206PartialContent);response->setBody(body);response->setContentTypeString(mime);response->addHeader("Accept-Ranges","bytes");response->addHeader("Content-Range","bytes "+std::to_string(start)+"-"+std::to_string(end)+"/"+std::to_string(size));response->addHeader("Content-Length",std::to_string(length));callback(response);
}

std::string hashPassword(const std::string& password) {
  unsigned char salt[16];
  if (RAND_bytes(salt, sizeof(salt)) != 1) return {};
  char encoded[256];
  int rc = argon2id_hash_encoded(3, 65536, 4, password.data(), password.size(), salt, sizeof(salt), 32, encoded, sizeof(encoded));
  return rc == ARGON2_OK ? std::string(encoded) : "";
}

bool verifyPassword(const std::string& password, const std::string& encoded) {
  if (encoded.empty()) return false;
  return argon2id_verify(encoded.c_str(), password.data(), password.size()) == ARGON2_OK;
}
} // namespace

ApiController::ApiController(Database& database) : database_(database) {}

void ApiController::registerRoutes() {
  drogon::app().registerHandler("/api/v1/health", [](const drogon::HttpRequestPtr&, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    Json::Value body; body["status"]="ok"; body["service"]="DropX"; callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/auth/register", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto json=request->getJsonObject();
    if (!json || !json->isMember("username") || (*json)["username"].asString().empty()) {
      Json::Value body; body["error"]="Username is required"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return;
    }
    if (!json->isMember("password") || (*json)["password"].asString().size()<8) {
      Json::Value body; body["error"]="Password must be at least 8 characters"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return;
    }
    auto username=(*json)["username"].asString();
    auto email=json->isMember("email") ? (*json)["email"].asString() : "";
    auto phone=json->isMember("phone") ? (*json)["phone"].asString() : "";
    if (email.empty() && phone.empty()) {
      Json::Value body; body["error"]="Email or phone number is required"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return;
    }
    auto passwordHash=hashPassword((*json)["password"].asString());
    if (passwordHash.empty()) {
      Json::Value body; body["error"]="Unable to secure password"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return;
    }
    auto id=uuid(); auto token=sha256(id+uuid());
    auto sql="INSERT INTO users(id,username,email,phone,password_hash,created_at) VALUES('"+escapeSql(id)+"','"+escapeSql(username)+"',"+(email.empty()?"NULL":"'"+escapeSql(email)+"'")+","+(phone.empty()?"NULL":"'"+escapeSql(phone)+"'")+",'"+escapeSql(passwordHash)+"','"+nowUtc()+"');";
    if (!database_.execute(sql)) {
      Json::Value body; body["error"]="Username, email, or phone already exists"; auto response=drogon::HttpResponse::newHttpJsonResponse(body); response->setStatusCode(drogon::k400BadRequest); callback(response); return;
    }
    Json::Value body=userJson(id,username); body["token"]=token; body["email"]=email; body["phone"]=phone; callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Post});

  drogon::app().registerHandler("/api/v1/auth/login", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto json=request->getJsonObject();
    if (!json || !json->isMember("identifier") || (*json)["identifier"].asString().empty()) {
      Json::Value body; body["error"]="Username, email, or phone is required"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return;
    }
    if (!json->isMember("password") || (*json)["password"].asString().empty()) {
      Json::Value body; body["error"]="Password is required"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return;
    }
    auto identifier=(*json)["identifier"].asString();
    auto password=(*json)["password"].asString();
    auto escaped=escapeSql(identifier);
    auto rows=database_.query("SELECT id,username,email,phone,password_hash FROM users WHERE username='"+escaped+"' OR email='"+escaped+"' OR phone='"+escaped+"' LIMIT 1;");
    if (rows.empty() || rows[0].size()<5 || !verifyPassword(password,rows[0][4])) {
      Json::Value body; body["error"]="Invalid login credentials"; auto response=drogon::HttpResponse::newHttpJsonResponse(body); response->setStatusCode(drogon::k401Unauthorized); callback(response); return;
    }
    auto token=sha256(rows[0][0]+uuid());
    Json::Value body=userJson(rows[0][0],rows[0][1]); body["token"]=token; body["email"]=rows[0][2]; body["phone"]=rows[0][3]; callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Post});

  drogon::app().registerHandler("/api/v1/files", [this](const drogon::HttpRequestPtr&, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    cleanupExpired(database_, std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads"));
    auto rows=database_.query("SELECT id,original_name,mime_type,size_bytes,status,created_at,expires_at FROM files WHERE deleted_at IS NULL ORDER BY created_at DESC LIMIT 100;");
    Json::Value files(Json::arrayValue); for (const auto& row:rows) { Json::Value file; file["id"]=row[0]; file["original_name"]=row[1]; file["mime_type"]=row[2]; file["size_bytes"]=std::stoll(row[3]); file["status"]=row[4]; file["created_at"]=row[5]; file["expires_at"]=row[6]; files.append(file); }
    callback(drogon::HttpResponse::newHttpJsonResponse(files));
  }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/files/upload", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    drogon::MultiPartParser parser; if (parser.parse(request)!=0 || parser.getFiles().empty()) { Json::Value body; body["error"]="A file is required"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return; }
    const auto& file=parser.getFiles()[0]; auto id=uuid(); auto storageKey=id+".bin";
    auto root=std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads"); std::filesystem::create_directories(root);
    auto target=std::filesystem::absolute(root/storageKey); if (file.saveAs(target.string())!=0) { Json::Value body; body["error"]="Upload could not be stored"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return; }
    auto size=std::filesystem::file_size(target); auto mime=detectMime(target,file.getFileName());
    if (isBlockedMime(mime)) { std::filesystem::remove(target); Json::Value body; body["error"]="This file type is not allowed"; auto response=drogon::HttpResponse::newHttpJsonResponse(body); response->setStatusCode(drogon::k415UnsupportedMediaType); callback(response); return; }
    const char* maxValue=std::getenv("DROPX_MAX_UPLOAD_BYTES"); if (maxValue && size>static_cast<std::uint64_t>(std::stoull(maxValue))) { std::filesystem::remove(target); Json::Value body; body["error"]="Upload exceeds the configured size limit"; auto response=drogon::HttpResponse::newHttpJsonResponse(body); response->setStatusCode(drogon::k413RequestEntityTooLarge); callback(response); return; }
    int expirationSeconds=86400; const auto& parameters=parser.getParameters(); auto parameter=parameters.find("expiration");
    if (parameter!=parameters.end()) { if(parameter->second=="1h") expirationSeconds=3600; else if(parameter->second=="6h") expirationSeconds=21600; else if(parameter->second=="24h") expirationSeconds=86400; else if(parameter->second=="7d") expirationSeconds=604800; }
    auto expires=nowUtc(expirationSeconds);
    auto sql="INSERT INTO files(id,original_name,mime_type,size_bytes,storage_key,created_at,expires_at) VALUES('"+id+"','"+escapeSql(file.getFileName())+"','"+escapeSql(mime)+"',"+std::to_string(size)+",'"+storageKey+"','"+nowUtc()+"','"+expires+"');";
    if (!database_.execute(sql)) { std::filesystem::remove(target); Json::Value body; body["error"]="Upload could not be recorded"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return; }
    if (mime.rfind("video/",0)==0 || mime.rfind("audio/",0)==0) { auto metadata=ffprobeMetadata(target); Json::StreamWriterBuilder writer; metadata["detected_mime"]=mime; database_.execute("INSERT INTO media_metadata(id,file_id,metadata,created_at) VALUES('"+uuid()+"','"+id+"','"+escapeSql(Json::writeString(writer,metadata))+"','"+nowUtc()+"');"); }
    auto thumbnail=generateThumbnail(target,id,mime); if(!thumbnail.empty()) database_.execute("INSERT INTO thumbnails(id,file_id,thumbnail,created_at) VALUES('"+uuid()+"','"+id+"','"+escapeSql(thumbnail)+"','"+nowUtc()+"');");
    Json::Value body; body["id"]=id; body["original_name"]=file.getFileName(); body["mime_type"]=mime; body["size_bytes"]=static_cast<Json::UInt64>(size); body["expires_at"]=expires; body["status"]="uploaded"; callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Post});

  drogon::app().registerHandler("/api/v1/files/{id}", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto id=pathSegment(request,3); auto rows=database_.query("SELECT original_name,mime_type,size_bytes,storage_key,expires_at FROM files WHERE id='"+escapeSql(id)+"' AND deleted_at IS NULL;");
    if(rows.empty()) { Json::Value body; body["error"]="File not found"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return; }
    Json::Value body; body["id"]=id; body["original_name"]=rows[0][0]; body["mime_type"]=rows[0][1]; body["size_bytes"]=std::stoll(rows[0][2]); body["expires_at"]=rows[0][4];
    auto metadata=database_.query("SELECT metadata FROM media_metadata WHERE file_id='"+escapeSql(id)+"' LIMIT 1;"); if(!metadata.empty()) { Json::CharReaderBuilder reader; Json::Value value; std::istringstream input(metadata[0][0]); std::string errors; Json::parseFromStream(reader,input,&value,&errors); body["media_metadata"]=value; }
    auto thumbnails=database_.query("SELECT thumbnail FROM thumbnails WHERE file_id='"+escapeSql(id)+"' LIMIT 1;"); if(!thumbnails.empty()) body["thumbnail"]="/api/v1/files/"+id+"/thumbnail";
    callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/files/{id}/download", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto id=pathSegment(request,3); auto rows=database_.query("SELECT original_name,mime_type,storage_key,expires_at FROM files WHERE id='"+escapeSql(id)+"' AND deleted_at IS NULL;");
    if(rows.empty() || rows[0][3]<nowUtc()) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    auto root=std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads"); auto path=root/rows[0][2]; if(!std::filesystem::exists(path)) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    serveFileRange(request,std::move(callback),path,rows[0][0],rows[0][1]);
  }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/files/{id}/thumbnail", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto id=pathSegment(request,3); auto rows=database_.query("SELECT thumbnail FROM thumbnails WHERE file_id='"+escapeSql(id)+"' LIMIT 1;"); if(rows.empty()) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    auto root=std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads"); auto path=root/"thumbnails"/rows[0][0]; if(!std::filesystem::exists(path)) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    callback(drogon::HttpResponse::newFileResponse(path.string(),rows[0][0],drogon::CT_IMAGE_JPG));
  }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/files/{id}/shares", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto fileId=pathSegment(request,3); auto files=database_.query("SELECT id FROM files WHERE id='"+escapeSql(fileId)+"' AND deleted_at IS NULL;"); if(files.empty()) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    auto json=request->getJsonObject(); int expirationSeconds=86400; std::string permission="download"; std::string maxDownloads="NULL";
    if(json) { if(json->isMember("permission")) permission=(*json)["permission"].asString(); if(json->isMember("expiration")) { auto value=(*json)["expiration"].asString(); if(value=="1h") expirationSeconds=3600; else if(value=="6h") expirationSeconds=21600; else if(value=="24h") expirationSeconds=86400; else if(value=="7d") expirationSeconds=604800; else if(value=="view_once") maxDownloads="1"; } if(json->isMember("max_downloads") && (*json)["max_downloads"].isInt()) maxDownloads=std::to_string(std::max(1,(*json)["max_downloads"].asInt())); }
    auto expires=nowUtc(expirationSeconds); auto token=uuid()+uuid(); auto tokenHash=sha256(token); auto shareId=uuid();
    auto sql="INSERT INTO shares(id,file_id,token_hash,permission_type,max_downloads,created_at,expires_at) VALUES('"+shareId+"','"+escapeSql(fileId)+"','"+tokenHash+"','"+escapeSql(permission)+"',"+(maxDownloads=="NULL"?"NULL":maxDownloads)+",'"+nowUtc()+"','"+expires+"');";
    if(!database_.execute(sql)) { Json::Value body; body["error"]="Unable to create share"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return; }
    Json::Value body; body["id"]=shareId; body["token"]=token; body["expires_at"]=expires; body["permission_type"]=permission; body["max_downloads"]=(maxDownloads=="NULL"?0:std::stoi(maxDownloads)); callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Post});

  drogon::app().registerHandler("/api/v1/public/shares/{token}", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto token=pathSegment(request,4); auto rows=database_.query("SELECT s.file_id,s.expires_at,s.revoked_at,s.max_downloads,s.download_count,f.original_name,f.mime_type,f.size_bytes,f.storage_key FROM shares s JOIN files f ON f.id=s.file_id WHERE s.token_hash='"+sha256(token)+"' AND f.deleted_at IS NULL;");
    if(rows.empty()||!rows[0][2].empty()||rows[0][1]<nowUtc()) { Json::Value body; body["error"]="This share has expired"; auto response=drogon::HttpResponse::newHttpJsonResponse(body); response->setStatusCode(drogon::k410Gone); callback(response); return; }
    if(!rows[0][3].empty()&&std::stoi(rows[0][4])>=std::stoi(rows[0][3])) { Json::Value body; body["error"]="This share has reached its access limit"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return; }
    Json::Value body; body["file_id"]=rows[0][0]; body["original_name"]=rows[0][5]; body["mime_type"]=rows[0][6]; body["size_bytes"]=std::stoll(rows[0][7]); body["expires_at"]=rows[0][1];
    auto thumbnails=database_.query("SELECT thumbnail FROM thumbnails WHERE file_id='"+escapeSql(rows[0][0])+"' LIMIT 1;"); if(!thumbnails.empty()) body["thumbnail_url"]="/api/v1/public/shares/"+token+"/thumbnail";
    callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Get});

  auto publicDownload=[this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto token=pathSegment(request,4); auto rows=database_.query("SELECT s.file_id,s.expires_at,s.revoked_at,s.download_count,s.max_downloads,f.original_name,f.mime_type,f.storage_key FROM shares s JOIN files f ON f.id=s.file_id WHERE s.token_hash='"+sha256(token)+"' AND f.deleted_at IS NULL;");
    if(rows.empty()||!rows[0][2].empty()||rows[0][1]<nowUtc()) { Json::Value body; body["error"]="This share has expired"; auto response=drogon::HttpResponse::newHttpJsonResponse(body); response->setStatusCode(drogon::k410Gone); callback(response); return; }
    if(!rows[0][4].empty()&&std::stoi(rows[0][3])>=std::stoi(rows[0][4])) { Json::Value body; body["error"]="Download limit reached"; callback(drogon::HttpResponse::newHttpJsonResponse(body)); return; }
    database_.execute("BEGIN IMMEDIATE; UPDATE shares SET download_count=download_count+1 WHERE token_hash='"+sha256(token)+"'; COMMIT;");
    auto root=std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads"); auto path=root/rows[0][7]; if(!std::filesystem::exists(path)) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    serveFileRange(request,std::move(callback),path,rows[0][5],rows[0][6]);
  };
  drogon::app().registerHandler("/api/v1/public/shares/{token}/download",publicDownload,{drogon::Get});
  drogon::app().registerHandler("/api/v1/public/shares/{token}/stream",publicDownload,{drogon::Get});

  drogon::app().registerHandler("/api/v1/public/shares/{token}/thumbnail", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto token=pathSegment(request,4); auto rows=database_.query("SELECT f.id,s.expires_at,s.revoked_at FROM shares s JOIN files f ON f.id=s.file_id WHERE s.token_hash='"+sha256(token)+"' AND f.deleted_at IS NULL;"); if(rows.empty()||!rows[0][2].empty()||rows[0][1]<nowUtc()) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    auto thumbs=database_.query("SELECT thumbnail FROM thumbnails WHERE file_id='"+escapeSql(rows[0][0])+"' LIMIT 1;"); if(thumbs.empty()) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    auto root=std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads"); auto path=root/"thumbnails"/thumbs[0][0]; if(!std::filesystem::exists(path)) { callback(drogon::HttpResponse::newNotFoundResponse()); return; }
    callback(drogon::HttpResponse::newFileResponse(path.string(),thumbs[0][0],drogon::CT_IMAGE_JPG));
  }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/shares", [this](const drogon::HttpRequestPtr&, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto rows=database_.query("SELECT s.id,s.file_id,s.permission_type,s.max_downloads,s.download_count,s.created_at,s.expires_at,s.revoked_at,f.original_name,f.mime_type,f.size_bytes FROM shares s JOIN files f ON f.id=s.file_id WHERE f.deleted_at IS NULL ORDER BY s.created_at DESC LIMIT 200;");
    Json::Value shares(Json::arrayValue);
    for(const auto& row:rows){Json::Value share;share["id"]=row[0];share["file_id"]=row[1];share["permission_type"]=row[2];share["max_downloads"]=row[3];share["download_count"]=row[4];share["created_at"]=row[5];share["expires_at"]=row[6];share["revoked_at"]=row[7];share["original_name"]=row[8];share["mime_type"]=row[9];share["size_bytes"]=std::stoll(row[10]);shares.append(share);}
    callback(drogon::HttpResponse::newHttpJsonResponse(shares));
  }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/shares/{id}", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto id=pathSegment(request,3);database_.execute("UPDATE shares SET revoked_at='"+nowUtc()+"' WHERE id='"+escapeSql(id)+"' AND revoked_at IS NULL;");Json::Value body;body["revoked"]=true;callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Delete});

  drogon::app().registerHandler("/api/v1/contacts", [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    if(request->method()==drogon::Get){auto rows=database_.query("SELECT id,contact_name,contact_identifier,created_at FROM contacts ORDER BY created_at DESC;");Json::Value contacts(Json::arrayValue);for(const auto& row:rows){Json::Value contact;contact["id"]=row[0];contact["name"]=row[1];contact["identifier"]=row[2];contact["created_at"]=row[3];contacts.append(contact);}callback(drogon::HttpResponse::newHttpJsonResponse(contacts));return;}
    auto json=request->getJsonObject();if(!json||!json->isMember("name")||!json->isMember("identifier")){Json::Value body;body["error"]="Name and identifier are required";callback(drogon::HttpResponse::newHttpJsonResponse(body));return;}auto name=(*json)["name"].asString();auto identifier=(*json)["identifier"].asString();auto id=uuid();if(!database_.execute("INSERT INTO contacts(id,user_id,contact_name,contact_identifier,created_at) VALUES('"+id+"','local','"+escapeSql(name)+"','"+escapeSql(identifier)+"','"+nowUtc()+"');")){Json::Value body;body["error"]="Contact already exists";callback(drogon::HttpResponse::newHttpJsonResponse(body));return;}Json::Value body;body["id"]=id;body["name"]=name;body["identifier"]=identifier;callback(drogon::HttpResponse::newHttpJsonResponse(body));
  }, {drogon::Get,drogon::Post});

  drogon::app().registerHandler("/api/v1/activity", [this](const drogon::HttpRequestPtr&, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    auto rows=database_.query("SELECT original_name,created_at FROM files ORDER BY created_at DESC LIMIT 50;");Json::Value activity(Json::arrayValue);for(const auto& row:rows){Json::Value item;item["type"]="upload";item["title"]="Uploaded "+row[0];item["created_at"]=row[1];activity.append(item);}callback(drogon::HttpResponse::newHttpJsonResponse(activity));
  }, {drogon::Get});
}
