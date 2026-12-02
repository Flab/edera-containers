//
// Created by Fabio Gagliardi on 17/11/18.
//

#ifndef EDERA_ENTITIES_H
#define EDERA_ENTITIES_H

#include <cstdint>

#include "edera/hash_table/dyn_hstable.h"
#include "edera/strings/fix_string.h"


namespace edera{
   namespace ecs{


       //==============
       //----ENTITY
       //==============
       //an entity is the hash of its name (hash_sdbm): 0 = empty entity
       struct entity{
           using name = edera::xstring<52>;
           using id   = uint32_t;

           id hash_id{0};

           bool empty()const{
               return hash_id == 0;
           }//()

           bool operator ==(const entity &_e)const{ return hash_id == _e.hash_id; }
           bool operator !=(const entity &_e)const{ return hash_id != _e.hash_id; }
       };//[]




       //=====================================================================================
       //  entity_table: the names of the living entities, keyed by their hash
       //
       //  - names are unique: create() of a name already there (or of a different name with
       //    the same hash) returns an empty entity
       //  - memory is explicit, like dhstable: reserve(n), expand(n); create() in a full
       //    table aborts (check full())
       //  - not thread-safe: protect a shared entity_table with an external lock
       //=====================================================================================
       class entity_table
       {
       public:
           entity_table()  = default;
           ~entity_table() = default;


           //destroys every entity and reserves room for numof_entities
           void reserve(size_t numof_entities){
               m_names.reserve(numof_entities);
           }//()

           //room for numof_entities more
           void expand(size_t numof_entities){
               m_names.expand(numof_entities);
           }//()


           //empty entity if the name (or its hash) is already there
           entity create(const char *_name){
               EDERA_MEM_ASSERT(_name != nullptr);
               entity e;
               e.hash_id = edera::hash_utils::hash_sdbm(_name);
               if(m_names.insert(e.hash_id, entity::name{_name}) == nullptr)
                   return entity{};
               return e;
           }//()

           //false if the entity is not there
           bool remove(const entity &_e){
               return m_names.remove(_e.hash_id);   //key 0 (empty entity): false
           }//()


           //nullptr if the entity is not there
           const entity::name* find_name(const entity &_e)const{
               return m_names.find(_e.hash_id);   //key 0 (empty entity): nullptr
           }//()

           bool contains(const entity &_e)const{
               return find_name(_e) != nullptr;
           }//()


           size_t size()const    { return m_names.size(); }
           size_t capacity()const{ return m_names.capacity(); }
           bool   empty()const   { return m_names.empty(); }
           bool   full()const    { return m_names.full(); }


       private:
           edera::dhstable<entity::name> m_names{};
       };//[]



   }//{}
}//{}

#endif//EDERA_ENTITIES_H
